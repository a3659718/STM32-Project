/**
 * @file    timebase.h
 * @brief   64-bit 微秒時間戳：TIM2（32-bit，1 MHz）+ 溢位計數。
 *
 * TIM2 每 71.6 分鐘溢位一次，溢位中斷把高 32 bit 加一。
 * 也作為 FreeRTOS run-time stats 的時間基準。
 */
#ifndef TIMEBASE_H
#define TIMEBASE_H

#include <stdint.h>
#include "board.h"

void     timebase_start(void);
uint64_t time_now_us(void);
uint32_t time_now_ms(void);

/** 在 CubeMX 產生的 HAL_TIM_PeriodElapsedCallback() 中呼叫 */
void     timebase_tim_irq(TIM_HandleTypeDef *htim);

#endif /* TIMEBASE_H */
