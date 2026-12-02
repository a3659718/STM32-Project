#include "app_state.h"
#include "config_store.h"
#include "tec_task.h"
#include "z_task.h"
#include "stream.h"
#include "log.h"
#include "FreeRTOS.h"
#include "semphr.h"

static SemaphoreHandle_t s_mtx;
static StaticSemaphore_t s_mtx_buf;
static volatile sys_state_t s_state = ST_BOOT;
static volatile uint32_t    s_faults;
static uint8_t s_selftest_done;
static uint8_t s_selftest_ok;

static const char *const k_names[] = { "BOOT", "SELFTEST", "IDLE", "TEC_SETTLING", "READY", "SWEEPING", "FAULT" };

static void lock(void)   { (void)xSemaphoreTake(s_mtx, portMAX_DELAY); }
static void unlock(void) { (void)xSemaphoreGive(s_mtx); }

/* 呼叫時必須已持有 mutex */
static void enter(sys_state_t next)
{
    if (next == s_state) {
        return;
    }
    LOG_I("state %s -> %s", k_names[s_state], k_names[next]);
    s_state = next;
    (void)event_post(EV_STATE_CHANGED, (uint32_t)next, 0);
}

void app_state_init(void)
{
    s_mtx = xSemaphoreCreateMutexStatic(&s_mtx_buf);
    s_state = ST_SELFTEST;
    s_faults = 0u;
    s_selftest_done = 0u;
    s_selftest_ok = 0u;
}

sys_state_t app_state_get(void) { return s_state; }
uint32_t    app_faults(void)    { return s_faults; }

void app_selftest_report(selftest_src_t src, bool ok)
{
    lock();
    s_selftest_done |= (uint8_t)(1u << src);
    if (ok) {
        s_selftest_ok |= (uint8_t)(1u << src);
    }
    if (s_selftest_done == (1u << SELFTEST_COUNT) - 1u && s_state == ST_SELFTEST) {
        /* TEC 子系統失敗 → FAULT；單一 AD5933 失敗只停用該通道（z_task 標記 offline） */
        if (s_selftest_ok & (1u << SELFTEST_TEC)) {
            enter(ST_IDLE);
        } else {
            s_faults |= FAULT_SELFTEST;
            enter(ST_FAULT);
        }
    }
    unlock();
}

err_t app_state_request(app_req_t req)
{
    err_t e = ERR_OK;
    lock();
    sys_state_t st = s_state;
    switch (req) {
    case REQ_TEC_ENABLE:
        if (st == ST_IDLE) {
            enter(ST_TEC_SETTLING);
        } else if (st != ST_TEC_SETTLING && st != ST_READY) {
            e = ERR_STATE;
        }
        break;

    case REQ_TEC_DISABLE:
        if (st == ST_SWEEPING) {
            e = ERR_BUSY;                     /* 先停掃頻再關溫控 */
        } else if (st == ST_TEC_SETTLING || st == ST_READY) {
            enter(ST_IDLE);
        }
        break;

    case REQ_SETPOINT_CHANGED:
        if (st == ST_READY) {
            enter(ST_TEC_SETTLING);
        } else if (st == ST_SWEEPING) {
            e = ERR_BUSY;
        }
        break;

    case REQ_TEC_STABLE:
        if (st == ST_TEC_SETTLING) {
            enter(ST_READY);
        }
        break;

    case REQ_TEC_UNSTABLE:
        if (st == ST_READY) {
            enter(ST_TEC_SETTLING);
        }
        /* SWEEPING 中不中斷：每點都記錄樣品溫度，由 PC 判斷是否採用 */
        break;

    case REQ_SWEEP_START:
        if (st == ST_READY || st == ST_SWEEPING ||
            (st == ST_IDLE && !config_get()->sweep_requires_tec)) {
            enter(ST_SWEEPING);
        } else {
            e = ERR_STATE;
        }
        break;

    case REQ_SWEEP_DONE:
        if (st == ST_SWEEPING && z_busy_mask() == 0u) {
            enter(tec_is_enabled() ? (tec_is_stable() ? ST_READY : ST_TEC_SETTLING) : ST_IDLE);
        }
        break;

    case REQ_CLEAR_FAULT:
        if (st == ST_FAULT) {
            s_faults = 0u;
            enter(ST_IDLE);
        }
        break;

    default:
        e = ERR_PARAM;
        break;
    }
    unlock();
    return e;
}

void app_fault_raise(uint32_t fault_bits)
{
    /* 先做不需要鎖的安全動作，保證即使 mutex 被卡住也能關 TEC */
    tec_force_off();
    z_request_stop(0x3u);

    lock();
    uint32_t newly = fault_bits & ~s_faults;
    s_faults |= fault_bits;
    enter(ST_FAULT);
    unlock();

    if (newly != 0u) {
        (void)event_post(EV_FAULT, newly, 0);
        LOG_E("FAULT 0x%04lx", (unsigned long)newly);
    }
}

void app_on_host_lost(void)
{
    z_request_stop(0x3u);
    if (!config_get()->keep_tec_on_host_loss) {
        tec_enable(false);
        (void)app_state_request(REQ_TEC_DISABLE);
    }
    LOG_W("host lost");
}
