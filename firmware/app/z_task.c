#include "z_task.h"
#include "app_config.h"
#include "app_state.h"
#include "ad5933.h"
#include "ad5933_calc.h"
#include "board.h"
#include "stream.h"
#include "supervisor.h"
#include "tec_task.h"
#include "timebase.h"
#include "log.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include <math.h>
#include <string.h>

typedef enum { Z_OP_SWEEP = 1 } z_op_t;

typedef struct {
    uint8_t  op;
    uint16_t sweep_id;
} z_cmd_t;

typedef struct {
    uint8_t           ch;
    uint32_t          hb_bit;
    ad5933_t          dev;
    QueueHandle_t     q;
    StaticQueue_t     q_buf;
    uint8_t           q_storage[4 * sizeof(z_cmd_t)];
    pl_z_config_t     cfg;
    bool              has_cfg;
    volatile bool     busy;
    volatile bool     stop;
    volatile bool     offline;
    volatile float    chip_temp;
    uint16_t          next_sweep_id;
    uint32_t          err_count;
    uint8_t           fail_streak;
    z_point_t         last_sweep[Z_MAX_POINTS];   /* 最近一次完整掃頻，供日後補送（TODO: CMD_Z_RESEND） */
} z_ctx_t;

static z_ctx_t s_z[Z_CHANNELS];

/* ---------- 對外 API（其他任務呼叫）---------- */
void z_init(uint8_t ch, i2c_bus_t *bus)
{
    z_ctx_t *c = &s_z[ch];
    memset(c, 0, sizeof(*c));
    c->ch = ch;
    c->hb_bit = (ch == 0u) ? HB_Z1 : HB_Z2;
    c->chip_temp = NAN;
    c->next_sweep_id = 1u;
    ad5933_bind(&c->dev, ch, bus);
    c->q = xQueueCreateStatic(4, sizeof(z_cmd_t), c->q_storage, &c->q_buf);
}

err_t z_validate_config(const pl_z_config_t *cfg)
{
    uint32_t mclk = cfg->ext_clock ? cfg->ext_mclk_hz : Z_MCLK_INTERNAL_HZ;
    if (cfg->range > 3u || cfg->points < 2u || cfg->points > Z_MAX_POINTS || mclk == 0u) {
        return ERR_PARAM;
    }
    if (!ad5933_settle_reg(cfg->settle_cycles, NULL, NULL)) {
        return ERR_PARAM;
    }
    float f0 = cfg->f_start_hz;
    float f1 = cfg->f_stop_hz;
    if (!(f0 > 0.0f) || !(f1 > f0) || f1 > ad5933_max_freq(mclk)) {   /* !(x>y) 同時擋 NaN */
        return ERR_PARAM;
    }
    return ERR_OK;
}

err_t z_set_config(uint8_t ch, const pl_z_config_t *cfg)
{
    if (ch >= Z_CHANNELS) {
        return ERR_PARAM;
    }
    z_ctx_t *c = &s_z[ch];
    if (c->busy) {
        return ERR_BUSY;
    }
    ERR_CHECK(z_validate_config(cfg));
    c->cfg = *cfg;
    c->has_cfg = true;
    return ERR_OK;
}

err_t z_start_sweep(uint8_t ch, uint16_t *sweep_id)
{
    if (ch >= Z_CHANNELS) {
        return ERR_PARAM;
    }
    z_ctx_t *c = &s_z[ch];
    if (c->offline) {
        return ERR_HW;
    }
    if (!c->has_cfg) {
        return ERR_STATE;
    }
    if (c->busy) {
        return ERR_BUSY;
    }
    z_cmd_t cmd = { Z_OP_SWEEP, c->next_sweep_id++ };
    c->busy = true;                      /* 先標記，避免狀態機在任務開始前就判定全部完成 */
    c->stop = false;
    if (xQueueSend(c->q, &cmd, 0) != pdTRUE) {
        c->busy = false;
        return ERR_NOMEM;
    }
    if (sweep_id != NULL) {
        *sweep_id = cmd.sweep_id;
    }
    return ERR_OK;
}

void z_request_stop(uint8_t mask)
{
    for (uint8_t ch = 0; ch < Z_CHANNELS; ch++) {
        if (mask & (1u << ch)) {
            s_z[ch].stop = true;
        }
    }
}

uint8_t z_busy_mask(void)
{
    uint8_t m = 0u;
    for (uint8_t ch = 0; ch < Z_CHANNELS; ch++) {
        if (s_z[ch].busy) {
            m |= (uint8_t)(1u << ch);
        }
    }
    return m;
}

bool     z_is_offline(uint8_t ch) { return ch < Z_CHANNELS && s_z[ch].offline; }
float    z_chip_temp(uint8_t ch)  { return ch < Z_CHANNELS ? s_z[ch].chip_temp : NAN; }
uint32_t z_err_count(uint8_t ch)  { return ch < Z_CHANNELS ? s_z[ch].err_count : 0u; }

/* ---------- 任務內部 ---------- */

/* 等「資料有效」；穩定時間很長（低頻 + 大穩定週期）時分段等待並持續回報心跳 */
static err_t wait_point(z_ctx_t *c, uint32_t timeout_ms)
{
    uint32_t waited = 0u;
    for (;;) {
        uint32_t chunk = (timeout_ms - waited) > 200u ? 200u : (timeout_ms - waited);
        err_t e = ad5933_wait_status(&c->dev, AD5933_ST_DATA_VALID, chunk, NULL);
        if (e != ERR_TIMEOUT) {
            return e;
        }
        waited += chunk;
        supervisor_heartbeat(c->hb_bit);
        if (waited >= timeout_ms || c->stop) {
            return c->stop ? ERR_ABORTED : ERR_TIMEOUT;
        }
    }
}

static uint32_t point_timeout_ms(const z_ctx_t *c, double f)
{
    uint16_t eff = 0u;
    (void)ad5933_settle_reg(c->cfg.settle_cycles, NULL, &eff);
    double settle_ms = (f > 0.0) ? (double)eff / f * 1000.0 : 0.0;
    double dft_ms = 1024.0 * 16.0 / (double)c->dev.mclk_hz * 1000.0;
    return (uint32_t)(settle_ms + dft_ms) + Z_POINT_TIMEOUT_MARGIN_MS;
}

static err_t do_sweep(z_ctx_t *c, uint16_t sweep_id)
{
    const pl_z_config_t *k = &c->cfg;
    ad5933_t *d = &c->dev;
    const bool log_sweep = (k->log_sweep != 0u);
    const uint16_t n = k->points;

    ERR_CHECK(ad5933_configure(d, k->range, k->pga_x5 != 0u, k->ext_clock != 0u, k->ext_mclk_hz));
    float tc;
    if (ad5933_measure_temp(d, &tc) == ERR_OK) {
        c->chip_temp = tc;
    }

    double f_inc = log_sweep ? 0.0 : ((double)k->f_stop_hz - (double)k->f_start_hz) / (double)(n - 1u);
    ERR_CHECK(ad5933_program_sweep(d, k->f_start_hz, f_inc, log_sweep ? 0u : (uint16_t)(n - 1u), k->settle_cycles));
    ERR_CHECK(ad5933_command(d, AD5933_FN_STANDBY));
    ERR_CHECK(ad5933_command(d, AD5933_FN_INIT));
    vTaskDelay(pdMS_TO_TICKS(Z_INIT_SETTLE_MS));
    ERR_CHECK(ad5933_command(d, AD5933_FN_START_SWEEP));

    for (uint16_t i = 0; i < n; i++) {
        if (c->stop) {
            return ERR_ABORTED;
        }
        double f = ad5933_sweep_freq(k->f_start_hz, k->f_stop_hz, n, i, log_sweep);
        if (log_sweep && i > 0u) {
            /* 晶片只會線性遞增；對數掃頻改為每點重寫起始頻率再 Init + Start */
            ERR_CHECK(ad5933_set_freq(d, AD5933_REG_START_FREQ, f));
            ERR_CHECK(ad5933_command(d, AD5933_FN_INIT));
            ERR_CHECK(ad5933_command(d, AD5933_FN_START_SWEEP));
        }
        ERR_CHECK(wait_point(c, point_timeout_ms(c, f)));

        z_point_t pt;
        memset(&pt, 0, sizeof(pt));
        ERR_CHECK(ad5933_read_data(d, &pt.re, &pt.im));
        pt.ts_us     = time_now_us();
        pt.freq_hz   = (float)f;
        pt.idx       = i;
        pt.sweep_id  = sweep_id;
        pt.ch        = c->ch;
        pt.flags     = ad5933_point_flags(pt.re, pt.im, Z_SAT_LIMIT, Z_LOW_SIGNAL_MAG);
        pt.temp_c100 = tec_last_temp_c100();
        if (i == (uint16_t)(n - 1u)) {
            pt.flags |= ZP_FLAG_LAST;
        }
        c->last_sweep[i] = pt;
        (void)stream_push_point(&pt);          /* 非阻塞；溢位由 stream 計數 */
        supervisor_heartbeat(c->hb_bit);

        if (!log_sweep && i + 1u < n) {
            ERR_CHECK(ad5933_command(d, AD5933_FN_INC_FREQ));
        }
    }
    return ERR_OK;
}

/* 閒置健康檢查；連續失敗就做匯流排復原 → 斷電重啟 → 標記離線 */
static void health_check(z_ctx_t *c)
{
    float tc;
    err_t e = ad5933_measure_temp(&c->dev, &tc);
    if (e == ERR_OK) {
        c->chip_temp = tc;
        c->fail_streak = 0u;
        c->offline = false;
        (void)ad5933_command(&c->dev, AD5933_FN_POWER_DOWN);
        return;
    }
    c->err_count++;
    if (++c->fail_streak < Z_I2C_RETRY) {
        i2c_bus_recover(c->dev.bus);
        (void)event_post(EV_I2C_RECOVERED, c->ch, (int32_t)e);
        return;
    }
    LOG_W("Z%u power cycle", (unsigned)(c->ch + 1u));
    board_z_power_cycle(c->ch);
    if (ad5933_probe(&c->dev) == ERR_OK) {
        c->fail_streak = 0u;
        c->offline = false;
    } else {
        c->offline = true;               /* monitor 會轉成 WARN_Zx_OFFLINE */
    }
}

void z_task(void *arg)
{
    z_ctx_t *c = &s_z[(uint8_t)(uintptr_t)arg];

    bool ok = (ad5933_probe(&c->dev) == ERR_OK);
    c->offline = !ok;
    app_selftest_report(c->ch == 0u ? SELFTEST_Z1 : SELFTEST_Z2, ok);
    if (!ok) {
        LOG_E("Z%u selftest failed", (unsigned)(c->ch + 1u));
    }

    TickType_t last_check = xTaskGetTickCount();
    for (;;) {
        supervisor_heartbeat(c->hb_bit);
        z_cmd_t cmd;
        if (xQueueReceive(c->q, &cmd, pdMS_TO_TICKS(500)) != pdTRUE) {
            if ((xTaskGetTickCount() - last_check) >= pdMS_TO_TICKS(Z_IDLE_CHECK_MS)) {
                last_check = xTaskGetTickCount();
                health_check(c);
            }
            continue;
        }
        if (cmd.op != Z_OP_SWEEP) {
            continue;
        }

        LOG_I("Z%u sweep %u start", (unsigned)(c->ch + 1u), (unsigned)cmd.sweep_id);
        err_t e = do_sweep(c, cmd.sweep_id);
        (void)ad5933_command(&c->dev, AD5933_FN_POWER_DOWN);
        if (e != ERR_OK && e != ERR_ABORTED) {
            c->err_count++;
        }
        uint32_t data = ((uint32_t)c->ch << 16) | cmd.sweep_id;
        (void)event_post(e == ERR_OK ? EV_SWEEP_DONE : EV_SWEEP_ABORTED, data, (int32_t)e);
        c->busy = false;
        (void)app_state_request(REQ_SWEEP_DONE);
        last_check = xTaskGetTickCount();
    }
}
