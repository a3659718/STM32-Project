/**
 * @file    spi_bus.h
 * @brief   共用 SPI 匯流排：mutex（具優先權繼承）+ 軟體片選 + 逾時。
 *
 * SPI2 上的 ADS1220 與 DAC8551 都用 Mode 1，所以不需要在交易間切換 CPOL/CPHA。
 * 若日後加了不同模式的元件，在 spi_dev_t 增加 mode 欄位並於 xfer 前重新設定。
 */
#ifndef SPI_BUS_H
#define SPI_BUS_H

#include <stdint.h>
#include "board.h"
#include "err.h"
#include "FreeRTOS.h"
#include "semphr.h"

typedef struct {
    SPI_HandleTypeDef *hspi;
    SemaphoreHandle_t  mutex;
    StaticSemaphore_t  mutex_buf;
    uint32_t           err_count;
} spi_bus_t;

typedef struct {
    spi_bus_t    *bus;
    GPIO_TypeDef *cs_port;
    uint16_t      cs_pin;
} spi_dev_t;

err_t spi_bus_init(spi_bus_t *b);

/** 全雙工傳輸；tx 為 NULL 時送 0x00，rx 為 NULL 時丟棄讀回資料。len ≤ 16。 */
err_t spi_dev_xfer(spi_dev_t *d, const uint8_t *tx, uint8_t *rx, uint16_t len);

#endif /* SPI_BUS_H */
