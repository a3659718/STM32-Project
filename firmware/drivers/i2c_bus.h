/**
 * @file    i2c_bus.h
 * @brief   I²C 匯流排封裝：中斷模式傳輸 + 任務阻塞等待 + 逾時 + 卡死復原。
 *
 * 設計：每條匯流排只被一個任務使用（tZ1 擁有 I2C1、tZ2 擁有 I2C2），因此不需要 mutex。
 * 傳輸用 HAL 的 *_IT API，完成 / 錯誤回呼裡 give semaphore，呼叫端在任務中 take（帶逾時）。
 */
#ifndef I2C_BUS_H
#define I2C_BUS_H

#include <stdint.h>
#include "board.h"
#include "err.h"
#include "FreeRTOS.h"
#include "semphr.h"

typedef struct {
    uint32_t xfer_ok;
    uint32_t nack;
    uint32_t timeout;
    uint32_t bus_err;
    uint32_t recover;
} i2c_stats_t;

typedef struct {
    I2C_HandleTypeDef *hi2c;
    GPIO_TypeDef      *scl_port;  /* 復原時暫時切成 GPIO；HAL_I2C_Init 會經由 MspInit 切回 AF */
    uint16_t           scl_pin;
    GPIO_TypeDef      *sda_port;
    uint16_t           sda_pin;
    /* 內部 */
    SemaphoreHandle_t  done;
    StaticSemaphore_t  done_buf;
    volatile int8_t    result;    /* 0 = 成功，<0 = 錯誤 */
    i2c_stats_t        stats;
} i2c_bus_t;

err_t i2c_bus_init(i2c_bus_t *b);

/** 純寫：[S][addr+W][data...][P] */
err_t i2c_bus_write(i2c_bus_t *b, uint8_t addr7, const uint8_t *data, uint16_t len);

/** 純讀：[S][addr+R][data...][P] */
err_t i2c_bus_read(i2c_bus_t *b, uint8_t addr7, uint8_t *data, uint16_t len);

/** 寫前綴後重啟讀：[S][addr+W][prefix...][Sr][addr+R][data...][P]。prefix 1 或 2 bytes。 */
err_t i2c_bus_write_read(i2c_bus_t *b, uint8_t addr7, const uint8_t *prefix, uint8_t prefix_len,
                         uint8_t *data, uint16_t len);

/** SDA 被從端拉住時的復原：手動打最多 9 個 SCL clock 後送 STOP，再重新初始化周邊。 */
void i2c_bus_recover(i2c_bus_t *b);

#endif /* I2C_BUS_H */
