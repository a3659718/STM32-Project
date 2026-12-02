#include "ad5933.h"
#include "ad5933_calc.h"
#include "app_config.h"
#include "FreeRTOS.h"
#include "task.h"

void ad5933_bind(ad5933_t *d, uint8_t id, i2c_bus_t *bus)
{
    d->id = id;
    d->bus = bus;
    d->addr7 = Z_I2C_ADDR;
    d->range = 0u;
    d->pga_x5 = false;
    d->ext_clk = false;
    d->mclk_hz = Z_MCLK_INTERNAL_HZ;
}

/* ---------- 暫存器存取 ---------- */
err_t ad5933_write_reg(ad5933_t *d, uint8_t reg, uint8_t val)
{
    uint8_t tx[2] = { reg, val };
    return i2c_bus_write(d->bus, d->addr7, tx, 2u);
}

static err_t set_pointer(ad5933_t *d, uint8_t reg)
{
    uint8_t tx[2] = { AD5933_CMD_ADDR_PTR, reg };
    return i2c_bus_write(d->bus, d->addr7, tx, 2u);
}

err_t ad5933_read_reg(ad5933_t *d, uint8_t reg, uint8_t *val)
{
    ERR_CHECK(set_pointer(d, reg));
    return i2c_bus_read(d->bus, d->addr7, val, 1u);
}

err_t ad5933_read_block(ad5933_t *d, uint8_t reg, uint8_t *buf, uint8_t n)
{
    ERR_CHECK(set_pointer(d, reg));
    uint8_t prefix[2] = { AD5933_CMD_BLOCK_READ, n };
    return i2c_bus_write_read(d->bus, d->addr7, prefix, 2u, buf, n);
}

/* ---------- 控制 ---------- */
err_t ad5933_configure(ad5933_t *d, uint8_t range, bool pga_x5, bool ext_clk, uint32_t ext_mclk_hz)
{
    if (range > 3u || (ext_clk && ext_mclk_hz == 0u)) {
        return ERR_PARAM;
    }
    d->range = range;
    d->pga_x5 = pga_x5;
    d->ext_clk = ext_clk;
    d->mclk_hz = ext_clk ? ext_mclk_hz : Z_MCLK_INTERNAL_HZ;

    uint8_t lo = ext_clk ? AD5933_CTRL_LO_EXT_CLK : 0u;
    ERR_CHECK(ad5933_write_reg(d, AD5933_REG_CTRL_LO, (uint8_t)(lo | AD5933_CTRL_LO_RESET)));
    ERR_CHECK(ad5933_write_reg(d, AD5933_REG_CTRL_LO, lo));
    return ad5933_command(d, AD5933_FN_STANDBY);
}

err_t ad5933_command(ad5933_t *d, ad5933_fn_t fn)
{
    return ad5933_write_reg(d, AD5933_REG_CTRL_HI, ad5933_ctrl_hi(fn, d->range, d->pga_x5));
}

err_t ad5933_set_freq(ad5933_t *d, uint8_t reg, double f_hz)
{
    uint32_t code;
    if (!ad5933_freq_code(f_hz, d->mclk_hz, &code)) {
        return ERR_PARAM;
    }
    ERR_CHECK(ad5933_write_reg(d, reg,               (uint8_t)(code >> 16)));
    ERR_CHECK(ad5933_write_reg(d, (uint8_t)(reg + 1), (uint8_t)(code >> 8)));
    return ad5933_write_reg(d, (uint8_t)(reg + 2), (uint8_t)code);
}

err_t ad5933_program_sweep(ad5933_t *d, double f_start, double f_inc, uint16_t n_inc, uint16_t settle_cycles)
{
    uint16_t settle_reg;
    if (n_inc > 511u || !ad5933_settle_reg(settle_cycles, &settle_reg, NULL)) {
        return ERR_PARAM;
    }
    if (f_start + f_inc * n_inc > (double)ad5933_max_freq(d->mclk_hz)) {
        return ERR_PARAM;
    }
    ERR_CHECK(ad5933_set_freq(d, AD5933_REG_START_FREQ, f_start));
    ERR_CHECK(ad5933_set_freq(d, AD5933_REG_FREQ_INC, f_inc));
    ERR_CHECK(ad5933_write_reg(d, AD5933_REG_NUM_INC,     (uint8_t)(n_inc >> 8)));
    ERR_CHECK(ad5933_write_reg(d, AD5933_REG_NUM_INC + 1, (uint8_t)n_inc));
    ERR_CHECK(ad5933_write_reg(d, AD5933_REG_SETTLE,      (uint8_t)(settle_reg >> 8)));
    return ad5933_write_reg(d, AD5933_REG_SETTLE + 1,     (uint8_t)settle_reg);
}

/* ---------- 讀取 ---------- */
err_t ad5933_read_status(ad5933_t *d, uint8_t *status)
{
    return ad5933_read_reg(d, AD5933_REG_STATUS, status);
}

err_t ad5933_wait_status(ad5933_t *d, uint8_t mask, uint32_t timeout_ms, uint16_t *polls)
{
    TickType_t start = xTaskGetTickCount();
    uint16_t n = 0u;
    for (;;) {
        uint8_t st;
        ERR_CHECK(ad5933_read_status(d, &st));
        n++;
        if (st & mask) {
            if (polls != NULL) {
                *polls = n;
            }
            return ERR_OK;
        }
        if ((xTaskGetTickCount() - start) >= pdMS_TO_TICKS(timeout_ms)) {
            return ERR_TIMEOUT;
        }
        vTaskDelay(pdMS_TO_TICKS(Z_POLL_INTERVAL_MS));   /* 讓出 CPU，不忙等 */
    }
}

err_t ad5933_read_data(ad5933_t *d, int16_t *re, int16_t *im)
{
    uint8_t b[4];
    ERR_CHECK(ad5933_read_block(d, AD5933_REG_REAL, b, 4u));
    *re = (int16_t)((b[0] << 8) | b[1]);
    *im = (int16_t)((b[2] << 8) | b[3]);
    return ERR_OK;
}

err_t ad5933_measure_temp(ad5933_t *d, float *temp_c)
{
    uint8_t b[2];
    ERR_CHECK(ad5933_command(d, AD5933_FN_MEASURE_TEMP));
    ERR_CHECK(ad5933_wait_status(d, AD5933_ST_TEMP_VALID, 20u, NULL));
    ERR_CHECK(ad5933_read_block(d, AD5933_REG_TEMP, b, 2u));
    *temp_c = ad5933_temp_from_raw((uint16_t)((b[0] << 8) | b[1]));
    return ERR_OK;
}

err_t ad5933_probe(ad5933_t *d)
{
    float t;
    ERR_CHECK(ad5933_configure(d, d->range, d->pga_x5, d->ext_clk, d->mclk_hz));
    ERR_CHECK(ad5933_measure_temp(d, &t));
    if (t < -40.0f || t > 125.0f) {
        return ERR_HW;          /* 讀到的值不合理：通訊雖有 ACK，但資料錯 */
    }
    return ad5933_command(d, AD5933_FN_POWER_DOWN);
}
