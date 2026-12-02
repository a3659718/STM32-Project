#include "tec_task.h"
#include "app_config.h"
#include "app_state.h"
#include "app_main.h"
#include "board.h"
#include "config_store.h"
#include "ads1220.h"
#include "dac8551.h"
#include "pid.h"
#include "tec_logic.h"
#include "supervisor.h"
#include "log.h"
#include "FreeRTOS.h"
#include "task.h"
#include <math.h>

#define DT_S   ((float)TEC_PERIOD_MS / 1000.0f)
#define SPI_FAIL_LIMIT 3

static volatile float    s_setpoint = 25.0f;
static volatile bool     s_enabled;
static volatile bool     s_stable;
static volatile float    s_temp = NAN;
static volatile float    s_out;
static volatile uint32_t s_spi_err;
static volatile bool     s_pid_dirty;
static volatile float    s_kp, s_ki, s_kd;

err_t tec_set_setpoint(float c)
{
    if (!(c >= TEC_SETPOINT_MIN_C && c <= TEC_SETPOINT_MAX_C)) {   /* 也擋掉 NaN */
        return ERR_PARAM;
    }
    s_setpoint = c;
    return ERR_OK;
}

float tec_get_setpoint(void) { return s_setpoint; }

void tec_enable(bool on)
{
    if (!on) {
        tec_force_off();
        return;
    }
    s_enabled = true;          /* 實際拉高 TEC_EN 由 tTec 在第一次算完 PID 後做 */
}

void tec_force_off(void)
{
    s_enabled = false;
    s_stable = false;
    board_pin_write(TEC_EN_PORT, TEC_EN_PIN, false);
}

err_t tec_set_pid(float kp, float ki, float kd)
{
    if (!(kp >= 0.0f && ki >= 0.0f && kd >= 0.0f) || kp > 10.0f || ki > 1.0f || kd > 100.0f) {
        return ERR_PARAM;
    }
    s_kp = kp;
    s_ki = ki;
    s_kd = kd;
    s_pid_dirty = true;
    return ERR_OK;
}

bool     tec_is_enabled(void)    { return s_enabled; }
bool     tec_is_stable(void)     { return s_stable; }
float    tec_last_temp(void)     { return s_temp; }
float    tec_last_output(void)   { return s_out; }
uint32_t tec_spi_errors(void)    { return s_spi_err; }

int16_t tec_last_temp_c100(void)
{
    float t = s_temp;
    if (isnan(t)) {
        return INT16_MIN;
    }
    return (int16_t)lrintf(t * 100.0f);
}

void tec_task(void *arg)
{
    (void)arg;
    config_t *cfg = config_get();
    spi_dev_t *adc = app_spi_ads();
    spi_dev_t *dac = app_spi_dac();

    pid_ctrl_t pid;
    ramp_t     ramp;
    stable_t   stab;
    runaway_t  rw;
    pid_init(&pid, cfg->pid_kp, cfg->pid_ki, cfg->pid_kd, -1.0f, 1.0f);
    stable_init(&stab, TEC_STABLE_BAND_C, TEC_STABLE_TIME_MS);
    runaway_init(&rw, TEC_RUNAWAY_U, TEC_RUNAWAY_WINDOW_MS, TEC_RUNAWAY_MIN_DELTA_C, TEC_RUNAWAY_MIN_ERR_C);
    s_kp = cfg->pid_kp;
    s_ki = cfg->pid_ki;
    s_kd = cfg->pid_kd;

    /* 開機自我測試：ADC 讀回設定、DAC 歸零 */
    bool ok = (ads1220_init(adc) == ERR_OK) && (dac8551_write_u(dac, 0.0f) == ERR_OK);
    app_selftest_report(SELFTEST_TEC, ok);
    if (!ok) {
        LOG_E("TEC selftest failed");
    }

    bool was_enabled = false;
    uint8_t spi_fail = 0u;
    TickType_t last = xTaskGetTickCount();

    for (;;) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(TEC_PERIOD_MS));
        supervisor_heartbeat(HB_TEC);

        if (s_pid_dirty) {
            s_pid_dirty = false;
            pid.kp = s_kp;
            pid.ki = s_ki;
            pid.kd = s_kd;
        }

        /* ADN8834 硬體故障腳（低電位有效） */
        if (s_enabled && !board_pin_read(TEC_FAULT_PORT, TEC_FAULT_PIN)) {
            app_fault_raise(FAULT_TEC_HW);
        }

        /* ---- 量溫度 ---- */
        float ratio;
        if (ads1220_read_ratio(adc, &ratio, 60u) != ERR_OK) {
            s_spi_err++;
            if (++spi_fail >= SPI_FAIL_LIMIT) {
                app_fault_raise(FAULT_SPI);
            }
            continue;
        }
        spi_fail = 0u;
        if (ntc_check(ratio, NTC_RATIO_OPEN, NTC_RATIO_SHORT) != NTC_OK) {
            s_temp = NAN;
            if (s_enabled) {
                app_fault_raise(FAULT_NTC_OPEN_SHORT);
            }
            continue;
        }
        float t = ntc_ohm_to_c(ntc_ratio_to_ohm(ratio, NTC_R_REF_OHM), &cfg->ntc_sample);
        s_temp = t;

        /* ---- 關閉狀態：輸出歸零、狀態重置 ---- */
        if (!s_enabled) {
            if (was_enabled) {
                (void)dac8551_write_u(dac, 0.0f);
                board_pin_write(TEC_EN_PORT, TEC_EN_PIN, false);
                was_enabled = false;
            }
            s_out = 0.0f;
            s_stable = false;
            continue;
        }
        if (!was_enabled) {                     /* 剛開啟：從目前溫度開始爬升，避免積分殘留 */
            pid_reset(&pid);
            ramp_reset(&ramp, t, TEC_RAMP_C_PER_S);
            stable_init(&stab, TEC_STABLE_BAND_C, TEC_STABLE_TIME_MS);
            runaway_reset(&rw);
            was_enabled = true;
        }

        /* ---- 安全檢查 ---- */
        if (t > cfg->t_max_c || t < cfg->t_min_c) {
            app_fault_raise(FAULT_OVER_TEMP);
            continue;
        }
        float sp  = s_setpoint;
        float err = sp - t;
        if (runaway_update(&rw, s_out, t, err, TEC_PERIOD_MS)) {
            app_fault_raise(FAULT_RUNAWAY);
            continue;
        }

        /* ---- 控制 ---- */
        float sp_r = ramp_step(&ramp, sp, DT_S);
        float u    = pid_step(&pid, sp_r, t, DT_S);
        if (dac8551_write_u(dac, u) != ERR_OK) {
            s_spi_err++;
            if (++spi_fail >= SPI_FAIL_LIMIT) {
                app_fault_raise(FAULT_SPI);
            }
            continue;
        }
        s_out = u;
        if (s_enabled) {                         /* 故障可能在這一週期中被其他任務觸發 */
            board_pin_write(TEC_EN_PORT, TEC_EN_PIN, true);
        }

        bool was_stable = s_stable;
        s_stable = stable_update(&stab, err, TEC_PERIOD_MS);
        if (s_stable != was_stable) {
            (void)app_state_request(s_stable ? REQ_TEC_STABLE : REQ_TEC_UNSTABLE);
        }
    }
}
