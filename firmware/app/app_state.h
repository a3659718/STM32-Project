/**
 * @file    app_state.h
 * @brief   系統狀態機（BOOT → SELFTEST → IDLE → TEC_SETTLING → READY → SWEEPING，任何狀態 → FAULT）。
 *
 * 所有狀態轉移都經過 app_state_request()，在一個 mutex 內判斷合法性與執行進入動作。
 * 故障一律鎖存：條件消失後仍需 PC 下 CLEAR_FAULT；若條件仍在，100 ms 內會再次觸發。
 */
#ifndef APP_STATE_H
#define APP_STATE_H

#include <stdint.h>
#include <stdbool.h>
#include "err.h"
#include "proto_defs.h"

typedef enum {
    REQ_TEC_ENABLE,
    REQ_TEC_DISABLE,
    REQ_SETPOINT_CHANGED,
    REQ_TEC_STABLE,          /* 由 tTec 回報 */
    REQ_TEC_UNSTABLE,
    REQ_SWEEP_START,         /* 由 tCmd 在啟動掃頻前要求 */
    REQ_SWEEP_DONE,          /* 由 tZx 在掃頻結束後回報 */
    REQ_CLEAR_FAULT,
} app_req_t;

typedef enum { SELFTEST_TEC = 0, SELFTEST_Z1, SELFTEST_Z2, SELFTEST_COUNT } selftest_src_t;

void        app_state_init(void);
sys_state_t app_state_get(void);
err_t       app_state_request(app_req_t req);

/** 各子系統開機自我測試完成後回報；全部回報後決定進 IDLE 或 FAULT */
void        app_selftest_report(selftest_src_t src, bool ok);

/** 任何任務都可呼叫（不可在 ISR）。立即關 TEC、停止掃頻、進 FAULT。 */
void        app_fault_raise(uint32_t fault_bits);
uint32_t    app_faults(void);

/** PC 心跳逾時：停止掃頻；依設定決定是否關 TEC */
void        app_on_host_lost(void);

#endif /* APP_STATE_H */
