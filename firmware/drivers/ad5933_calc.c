#include "ad5933_calc.h"
#include "proto_defs.h"
#include <math.h>

bool ad5933_freq_code(double f_hz, uint32_t mclk_hz, uint32_t *code)
{
    if (f_hz < 0.0 || mclk_hz == 0u || code == NULL) {
        return false;
    }
    double c = f_hz / ((double)mclk_hz / 4.0) * 134217728.0;   /* 2^27 */
    c = floor(c + 0.5);
    if (c > 16777215.0) {                                       /* 24-bit 上限 */
        return false;
    }
    *code = (uint32_t)c;
    return true;
}

bool ad5933_settle_reg(uint16_t cycles, uint16_t *reg, uint16_t *effective)
{
    uint16_t mult_bits, n, mult;
    if (cycles <= 511u) {
        mult_bits = 0u; mult = 1u; n = cycles;
    } else if (cycles <= 1022u) {
        mult_bits = 1u; mult = 2u; n = (uint16_t)((cycles + 1u) / 2u);
    } else if (cycles <= 2044u) {
        mult_bits = 3u; mult = 4u; n = (uint16_t)((cycles + 3u) / 4u);
    } else {
        return false;
    }
    if (reg != NULL) {
        *reg = (uint16_t)((mult_bits << 9) | n);
    }
    if (effective != NULL) {
        *effective = (uint16_t)(n * mult);
    }
    return true;
}

uint8_t ad5933_ctrl_hi(ad5933_fn_t fn, uint8_t range, bool pga_x5)
{
    /* D15–D12 功能、D11 保留、D10–D9 振幅、D8 PGA（1 = ×1，0 = ×5） */
    return (uint8_t)(((uint8_t)fn << 4) | ((range & 0x3u) << 1) | (pga_x5 ? 0u : 1u));
}

float ad5933_temp_from_raw(uint16_t raw)
{
    raw &= 0x3FFFu;
    if (raw & 0x2000u) {
        return ((float)raw - 16384.0f) / 32.0f;
    }
    return (float)raw / 32.0f;
}

float ad5933_window_cycles(float f_hz, uint32_t mclk_hz)
{
    return f_hz * 1024.0f * 16.0f / (float)mclk_hz;
}

float ad5933_max_freq(uint32_t mclk_hz)
{
    float f = (float)mclk_hz / 160.0f;
    return f < 100000.0f ? f : 100000.0f;
}

double ad5933_sweep_freq(double f_start, double f_stop, uint16_t n, uint16_t i, bool log)
{
    if (n < 2u) {
        return f_start;
    }
    double t = (double)i / (double)(n - 1u);
    if (log && f_start > 0.0) {
        return f_start * pow(f_stop / f_start, t);
    }
    return f_start + (f_stop - f_start) * t;
}

uint8_t ad5933_point_flags(int16_t re, int16_t im, int32_t sat_limit, int32_t low_mag)
{
    uint8_t flags = 0u;
    int32_t ar = re < 0 ? -(int32_t)re : re;
    int32_t ai = im < 0 ? -(int32_t)im : im;
    if (ar >= sat_limit || ai >= sat_limit) {
        flags |= ZP_FLAG_SAT;
    }
    int64_t mag2 = (int64_t)re * re + (int64_t)im * im;
    if (mag2 < (int64_t)low_mag * low_mag) {
        flags |= ZP_FLAG_LOW;
    }
    return flags;
}
