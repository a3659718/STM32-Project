/**
 * @file    z_task.h
 * @brief   AD5933 通道任務：每顆晶片一個任務，獨佔自己的 I²C 匯流排。
 *          其他任務只透過下面的函式送命令（內部是佇列），不直接碰硬體。
 */
#ifndef Z_TASK_H
#define Z_TASK_H

#include <stdint.h>
#include <stdbool.h>
#include "err.h"
#include "proto_defs.h"
#include "i2c_bus.h"

void     z_init(uint8_t ch, i2c_bus_t *bus);
void     z_task(void *arg);              /* arg = (void *)(uintptr_t)ch */

/** 驗證並儲存掃頻設定（通道忙碌時回 ERR_BUSY） */
err_t    z_set_config(uint8_t ch, const pl_z_config_t *cfg);
/** 啟動掃頻，回傳這次的 sweep_id */
err_t    z_start_sweep(uint8_t ch, uint16_t *sweep_id);
/** 要求停止（bit0 = 通道 1，bit1 = 通道 2），會在下一點前生效 */
void     z_request_stop(uint8_t mask);

uint8_t  z_busy_mask(void);
bool     z_is_offline(uint8_t ch);
float    z_chip_temp(uint8_t ch);        /* 最近一次量到的 AD5933 晶片溫度，未量過為 NaN */
uint32_t z_err_count(uint8_t ch);

/** 純邏輯驗證，cmd_dispatch 與單元測試共用 */
err_t    z_validate_config(const pl_z_config_t *cfg);

#endif /* Z_TASK_H */
