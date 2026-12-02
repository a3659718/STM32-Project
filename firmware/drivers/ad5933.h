/**
 * @file    ad5933.h
 * @brief   AD5933 阻抗轉換器驅動（I²C）。只提供暫存器層級操作；掃頻流程在 app/z_task.c。
 *
 * 執行緒安全：每個 ad5933_t 只能由擁有它的任務呼叫（tZ1 / tZ2）。
 */
#ifndef AD5933_H
#define AD5933_H

#include <stdint.h>
#include <stdbool.h>
#include "err.h"
#include "i2c_bus.h"
#include "ad5933_regs.h"

typedef struct {
    uint8_t    id;          /* 0 / 1 */
    i2c_bus_t *bus;
    uint8_t    addr7;       /* 固定 0x0D */
    /* 目前設定（寫控制暫存器時每次都要帶上振幅與 PGA） */
    uint8_t    range;       /* z_range_t */
    bool       pga_x5;
    bool       ext_clk;
    uint32_t   mclk_hz;
} ad5933_t;

void  ad5933_bind(ad5933_t *d, uint8_t id, i2c_bus_t *bus);

err_t ad5933_write_reg(ad5933_t *d, uint8_t reg, uint8_t val);
err_t ad5933_read_reg(ad5933_t *d, uint8_t reg, uint8_t *val);
err_t ad5933_read_block(ad5933_t *d, uint8_t reg, uint8_t *buf, uint8_t n);

/** 設定振幅、PGA、時脈來源，並做一次軟體 reset */
err_t ad5933_configure(ad5933_t *d, uint8_t range, bool pga_x5, bool ext_clk, uint32_t ext_mclk_hz);

/** 寫控制暫存器功能碼（自動帶上目前振幅與 PGA） */
err_t ad5933_command(ad5933_t *d, ad5933_fn_t fn);

/** 寫 24-bit 頻率暫存器（AD5933_REG_START_FREQ 或 AD5933_REG_FREQ_INC） */
err_t ad5933_set_freq(ad5933_t *d, uint8_t reg, double f_hz);

/** 一次寫入掃頻參數：起始、遞增、遞增次數、穩定週期 */
err_t ad5933_program_sweep(ad5933_t *d, double f_start, double f_inc, uint16_t n_inc, uint16_t settle_cycles);

err_t ad5933_read_status(ad5933_t *d, uint8_t *status);

/** 每 Z_POLL_INTERVAL_MS 輪詢一次直到 (status & mask) != 0；等待期間讓出 CPU */
err_t ad5933_wait_status(ad5933_t *d, uint8_t mask, uint32_t timeout_ms, uint16_t *polls);

/** 區塊讀 0x94–0x97 → 實部、虛部 */
err_t ad5933_read_data(ad5933_t *d, int16_t *re, int16_t *im);

/** 量測晶片內部溫度（約 1 ms），精度約 ±2 °C */
err_t ad5933_measure_temp(ad5933_t *d, float *temp_c);

/** 開機自我測試：能讀狀態暫存器且溫度合理 */
err_t ad5933_probe(ad5933_t *d);

#endif /* AD5933_H */
