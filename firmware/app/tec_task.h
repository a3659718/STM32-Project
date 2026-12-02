/**
 * @file    tec_task.h
 * @brief   TEC 溫控任務（10 Hz）：讀 NTC → 安全檢查 → PID → 寫 DAC。
 *
 * 其他任務只透過這裡的 setter/getter 互動；float 讀寫在 Cortex-M4 上是單一指令，不需要鎖。
 */
#ifndef TEC_TASK_H
#define TEC_TASK_H

#include <stdint.h>
#include <stdbool.h>
#include "err.h"

void     tec_task(void *arg);

err_t    tec_set_setpoint(float c);
float    tec_get_setpoint(void);
void     tec_enable(bool on);
/** 任何任務可呼叫：立即拉低 TEC_EN（不經 SPI），下一週期 DAC 歸零 */
void     tec_force_off(void);
err_t    tec_set_pid(float kp, float ki, float kd);

bool     tec_is_enabled(void);
bool     tec_is_stable(void);
float    tec_last_temp(void);
int16_t  tec_last_temp_c100(void);
float    tec_last_output(void);
uint32_t tec_spi_errors(void);

#endif /* TEC_TASK_H */
