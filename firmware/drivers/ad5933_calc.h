/**
 * @file    ad5933_calc.h
 * @brief   AD5933 純計算：頻率碼、穩定週期暫存器、控制字、溫度換算、掃頻頻率表。
 *          不碰硬體，可在 PC 上單元測試。
 */
#ifndef AD5933_CALC_H
#define AD5933_CALC_H

#include <stdint.h>
#include <stdbool.h>
#include "ad5933_regs.h"

/** 頻率 → 24-bit 頻率碼：code = f / (MCLK/4) × 2^27。超出 24-bit 回傳 false。 */
bool ad5933_freq_code(double f_hz, uint32_t mclk_hz, uint32_t *code);

/** 穩定週期 → 暫存器值（含 ×1/×2/×4 倍率）。cycles > 2044 回傳 false。
 *  實際生效週期數（向上取整後）放在 *effective。 */
bool ad5933_settle_reg(uint16_t cycles, uint16_t *reg, uint16_t *effective);

/** 控制暫存器高 byte：功能碼 | 振幅 | PGA。range 為 z_range_t（0–3）。 */
uint8_t ad5933_ctrl_hi(ad5933_fn_t fn, uint8_t range, bool pga_x5);

/** 溫度暫存器原始值 → °C */
float ad5933_temp_from_raw(uint16_t raw);

/** DFT 視窗（1024 點，取樣率 MCLK/16）涵蓋多少個激發週期。< 1 結果不可信。 */
float ad5933_window_cycles(float f_hz, uint32_t mclk_hz);

/** 此 MCLK 下建議的最高激發頻率 */
float ad5933_max_freq(uint32_t mclk_hz);

/** 第 i 點的頻率（0 ≤ i < n）。log = true 為對數分布。 */
double ad5933_sweep_freq(double f_start, double f_stop, uint16_t n, uint16_t i, bool log);

/** 標記：飽和或訊號過小（回傳 ZP_FLAG_* 組合） */
uint8_t ad5933_point_flags(int16_t re, int16_t im, int32_t sat_limit, int32_t low_mag);

#endif /* AD5933_CALC_H */
