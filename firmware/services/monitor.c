#include "monitor.h"
#include "app_config.h"
#include "app_state.h"
#include "app_main.h"
#include "cmd_dispatch.h"
#include "board.h"
#include "config_store.h"
#include "tec_task.h"
#include "z_task.h"
#include "stream.h"
#include "supervisor.h"
#include "timebase.h"
#include "usb_link.h"
#include "log.h"
#include "FreeRTOS.h"
#include "task.h"
#include <string.h>
#include <math.h>

#define ADC_OVERSAMPLE   8
#define ADC_VREF         3.3f
#define ADC_FULL         4095.0f
#define FAULT_DEBOUNCE   3          /* 連續 3 次（300 ms）超標才判定故障 */

/* 分壓比與換算係數：依實際電路填入，量產時以校正值覆寫 */
#define K_VIN            5.0f
#define K_3V3            2.0f
#define K_5VA            2.0f
#define ITEC_ZERO_V      1.25f      /* ADN8834 ITEC 零電流電壓 */
#define ITEC_V_PER_A     0.40f
#define VTEC_ZERO_V      1.25f
#define VTEC_GAIN        4.0f

static uint16_t s_adc[ADC_CH_COUNT * ADC_OVERSAMPLE];
static volatile uint32_t s_warns;
static volatile uint32_t s_last_ping_ms;
static volatile uint8_t  s_pinged;

typedef struct {
    float vin, v3v3, v5a, itec, vtec, heatsink;
} meas_t;
static meas_t s_m;

static uint32_t s_cpu_load_x10;
static uint16_t s_min_stack;       /* 所有任務中最小的剩餘 stack（word） */
static bool     s_stack_low;       /* 有任務剩餘 < 25% */

void monitor_init(void)
{
    memset(s_adc, 0, sizeof(s_adc));
}

uint32_t monitor_warns(void) { return s_warns; }

void monitor_host_ping(void)
{
    s_last_ping_ms = time_now_ms();
    s_pinged = 1u;
}

static float adc_avg_v(int ch)
{
    uint32_t sum = 0u;
    for (int i = 0; i < ADC_OVERSAMPLE; i++) {
        sum += s_adc[i * ADC_CH_COUNT + ch];
    }
    return ((float)sum / ADC_OVERSAMPLE) * ADC_VREF / ADC_FULL;
}

static void sample(void)
{
    s_m.vin  = adc_avg_v(ADC_CH_VIN) * K_VIN;
    s_m.v3v3 = adc_avg_v(ADC_CH_3V3) * K_3V3;
    s_m.v5a  = adc_avg_v(ADC_CH_5VA) * K_5VA;
    s_m.itec = fabsf(adc_avg_v(ADC_CH_ITEC) - ITEC_ZERO_V) / ITEC_V_PER_A;
    s_m.vtec = (adc_avg_v(ADC_CH_VTEC) - VTEC_ZERO_V) * VTEC_GAIN;
    float ratio = adc_avg_v(ADC_CH_HEATSINK) / ADC_VREF;
    if (ntc_check(ratio, NTC_RATIO_OPEN, NTC_RATIO_SHORT) == NTC_OK) {
        s_m.heatsink = ntc_ohm_to_c(ntc_ratio_to_ohm(ratio, NTC_R_REF_OHM), &config_get()->ntc_heatsink);
    } else {
        s_m.heatsink = NAN;
    }
}

static bool pct_off(float v, float nominal, float pct)
{
    return fabsf(v - nominal) > nominal * pct / 100.0f;
}

/* 去彈跳：條件連續成立 FAULT_DEBOUNCE 次才回傳 true */
static bool debounce(uint8_t *cnt, bool cond)
{
    if (!cond) {
        *cnt = 0u;
        return false;
    }
    if (*cnt < FAULT_DEBOUNCE) {
        (*cnt)++;
    }
    return *cnt >= FAULT_DEBOUNCE;
}

static void check_limits(void)
{
    static uint8_t c_vin, c_rail, c_itec, c_hs;
    uint32_t w = 0u;
    bool tec_on = tec_is_enabled();

    if (s_m.vin < MON_VIN_WARN_V) {
        w |= WARN_VIN;
    }
    /* 只靠 USB 供電時沒有 12 V 是正常的；TEC 開著才算故障 */
    if (debounce(&c_vin, tec_on && s_m.vin < MON_VIN_FAULT_V)) {
        app_fault_raise(FAULT_VIN);
    }
    if (pct_off(s_m.v3v3, 3.3f, MON_RAIL_WARN_PCT) || pct_off(s_m.v5a, 5.0f, MON_RAIL_WARN_PCT)) {
        w |= WARN_RAIL;
    }
    if (debounce(&c_rail, pct_off(s_m.v3v3, 3.3f, MON_RAIL_FAULT_PCT) || pct_off(s_m.v5a, 5.0f, MON_RAIL_FAULT_PCT))) {
        app_fault_raise(FAULT_RAIL);
    }
    if (s_m.itec > MON_ITEC_WARN_A) {
        w |= WARN_ITEC;
    }
    if (debounce(&c_itec, s_m.itec > MON_ITEC_FAULT_A)) {
        app_fault_raise(FAULT_TEC_OVERCUR);
    }
    if (!isnan(s_m.heatsink) && s_m.heatsink > MON_HEATSINK_WARN_C) {
        w |= WARN_HEATSINK;
    }
    if (debounce(&c_hs, isnan(s_m.heatsink) || s_m.heatsink > MON_HEATSINK_FAULT_C)) {
        app_fault_raise(FAULT_HEATSINK);       /* 散熱片 NTC 開短路也當故障：看不到就不能加熱 */
    }

    sys_state_t st = app_state_get();
    if ((st == ST_READY || st == ST_SWEEPING) && fabsf(tec_last_temp() - tec_get_setpoint()) > 1.0f) {
        w |= WARN_TEMP_DEV;
    }
    for (uint8_t ch = 0; ch < Z_CHANNELS; ch++) {
        if (z_is_offline(ch)) {
            w |= (ch == 0u) ? WARN_Z1_OFFLINE : WARN_Z2_OFFLINE;
        }
        float tc = z_chip_temp(ch);
        if (!isnan(tc) && fabsf(tc - config_get()->z_calib_chip_temp_c[ch]) > 5.0f) {
            w |= WARN_Z_TEMP_DRIFT;
        }
    }
    if (s_stack_low) {
        w |= WARN_STACK;
    }

    /* 主機心跳 */
    if (s_pinged && (time_now_ms() - s_last_ping_ms) > HOST_HB_TIMEOUT_MS) {
        w |= WARN_HOST_LOST;
        if (!(s_warns & WARN_HOST_LOST)) {
            (void)event_post(EV_HOST_LOST, 0u, 0);
            app_on_host_lost();
        }
    }

    uint32_t newly = w & ~s_warns;
    s_warns = w;
    if (newly != 0u) {
        (void)event_post(EV_WARN, newly, 0);
        LOG_W("warn +0x%04lx", (unsigned long)newly);
    }
}

static void update_rtos_stats(void)
{
    static uint32_t last_total, last_idle;
    uint32_t total = (uint32_t)time_now_us();
    uint32_t idle  = ulTaskGetIdleRunTimeCounter();
    uint32_t dt = total - last_total;
    uint32_t di = idle - last_idle;
    if (dt > 0u && di <= dt) {
        s_cpu_load_x10 = 1000u - (uint32_t)((uint64_t)di * 1000u / dt);
    }
    last_total = total;
    last_idle = idle;

    const app_task_t *tasks;
    size_t n = app_tasks(&tasks);
    uint16_t min_words = 0xFFFFu;
    bool low = false;
    for (size_t i = 0; i < n; i++) {
        if (tasks[i].handle == NULL) {
            continue;
        }
        UBaseType_t hw = uxTaskGetStackHighWaterMark(tasks[i].handle);
        if (hw < min_words) {
            min_words = (uint16_t)hw;
        }
        if (hw * 4u < tasks[i].stack_words) {
            low = true;
            LOG_W("stack low: %s %u/%u", tasks[i].name, (unsigned)hw, (unsigned)tasks[i].stack_words);
        }
    }
    s_min_stack = min_words;
    s_stack_low = low;
}

void monitor_fill_status(pl_status_t *st)
{
    memset(st, 0, sizeof(*st));
    st->ts_us = time_now_us();
    st->state = (uint8_t)app_state_get();
    st->tec_enabled = tec_is_enabled() ? 1u : 0u;
    st->tec_stable = tec_is_stable() ? 1u : 0u;
    st->z_busy_mask = z_busy_mask();
    st->faults = app_faults();
    st->warns = s_warns;
    st->t_sample_c = tec_last_temp();
    st->t_setpoint_c = tec_get_setpoint();
    st->tec_output = tec_last_output();
    st->t_heatsink_c = s_m.heatsink;
    st->vin_v = s_m.vin;
    st->v3v3 = s_m.v3v3;
    st->v5a = s_m.v5a;
    st->itec_a = s_m.itec;
    st->vtec_v = s_m.vtec;
    for (uint8_t ch = 0; ch < Z_CHANNELS; ch++) {
        st->z_chip_temp_c[ch] = z_chip_temp(ch);
        st->err_i2c[ch] = z_err_count(ch);
    }
    st->cpu_load_pct10 = (uint16_t)s_cpu_load_x10;
    st->min_stack_words = s_min_stack;
    st->err_spi = tec_spi_errors();
    st->point_overflow = stream_point_overflow();
    st->frame_crc_err = cmd_frame_crc_errors();
}

void monitor_task(void *arg)
{
    (void)arg;
    HAL_ADC_Start_DMA(&hadc1, (uint32_t *)s_adc, ADC_CH_COUNT * ADC_OVERSAMPLE);   /* circular */
    TickType_t last = xTaskGetTickCount();
    uint32_t since_telem = 0u;
    for (;;) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(MON_PERIOD_MS));
        supervisor_heartbeat(HB_MON);
        sample();
        check_limits();

        since_telem += MON_PERIOD_MS;
        if (since_telem >= MON_TELEM_PERIOD_MS) {
            since_telem = 0u;
            update_rtos_stats();
            if (usb_link_connected()) {
                pl_status_t st;
                monitor_fill_status(&st);
                (void)usb_link_send(PT_TELEM, USB_SEQ_AUTO, &st, (uint16_t)sizeof(st), USB_TX_TIMEOUT_MS);
            }
        }
    }
}
