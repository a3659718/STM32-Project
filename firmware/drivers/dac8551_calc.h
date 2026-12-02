/**
 * @file    dac8551_calc.h
 * @brief   TEC 輸出 u（-1 ~ +1）→ DAC8551 碼。純邏輯，可在 PC 上測試。
 */
#ifndef DAC8551_CALC_H
#define DAC8551_CALC_H

#include <stdint.h>

/** -1 → 1、0 → 32768、+1 → 65535；超出範圍自動限幅 */
uint16_t dac8551_u_to_code(float u);

#endif /* DAC8551_CALC_H */
