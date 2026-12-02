#include "spi_bus.h"
#include "app_config.h"
#include <string.h>

#define SPI_MAX_XFER 16

err_t spi_bus_init(spi_bus_t *b)
{
    b->mutex = xSemaphoreCreateMutexStatic(&b->mutex_buf);   /* mutex 才有優先權繼承 */
    b->err_count = 0u;
    return (b->mutex != NULL) ? ERR_OK : ERR_NOMEM;
}

err_t spi_dev_xfer(spi_dev_t *d, const uint8_t *tx, uint8_t *rx, uint16_t len)
{
    uint8_t txb[SPI_MAX_XFER];
    uint8_t rxb[SPI_MAX_XFER];
    if (len == 0u || len > SPI_MAX_XFER) {
        return ERR_PARAM;
    }
    if (tx != NULL) {
        memcpy(txb, tx, len);
    } else {
        memset(txb, 0x00, len);
    }

    if (xSemaphoreTake(d->bus->mutex, pdMS_TO_TICKS(SPI_MUTEX_TIMEOUT_MS)) != pdTRUE) {
        d->bus->err_count++;
        return ERR_TIMEOUT;           /* 呼叫端視為故障，不可無限等待 */
    }
    board_pin_write(d->cs_port, d->cs_pin, false);
    /* 10 Hz、每次幾個 byte，用阻塞式傳輸即可（1 MHz 下 3 bytes 約 24 µs） */
    HAL_StatusTypeDef st = HAL_SPI_TransmitReceive(d->bus->hspi, txb, rxb, len, SPI_XFER_TIMEOUT_MS);
    board_pin_write(d->cs_port, d->cs_pin, true);
    xSemaphoreGive(d->bus->mutex);

    if (st != HAL_OK) {
        d->bus->err_count++;
        return (st == HAL_TIMEOUT) ? ERR_TIMEOUT : ERR_IO;
    }
    if (rx != NULL) {
        memcpy(rx, rxb, len);
    }
    return ERR_OK;
}
