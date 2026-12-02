#include "ads1220.h"
#include "FreeRTOS.h"
#include "task.h"

#define ADS_CMD_RESET  0x06
#define ADS_CMD_START  0x08
#define ADS_CMD_RDATA  0x10
#define ADS_CMD_RREG   0x20
#define ADS_CMD_WREG   0x40

/* reg0: AIN0-AIN1、增益 1、PGA bypass
 * reg1: 20 SPS normal mode、連續轉換
 * reg2: 外部參考 REFP0/REFN0、50/60 Hz 同時抑制
 * reg3: DRDY 只出現在 DRDY 腳 */
static const uint8_t k_cfg[4] = { 0x01, 0x04, 0x70, 0x00 };

err_t ads1220_init(spi_dev_t *d)
{
    uint8_t cmd = ADS_CMD_RESET;
    ERR_CHECK(spi_dev_xfer(d, &cmd, NULL, 1u));
    vTaskDelay(pdMS_TO_TICKS(1));

    uint8_t wr[5] = { (uint8_t)(ADS_CMD_WREG | (0u << 2) | 3u), k_cfg[0], k_cfg[1], k_cfg[2], k_cfg[3] };
    ERR_CHECK(spi_dev_xfer(d, wr, NULL, 5u));

    /* 讀回比對：能確認 SPI 線路、模式與片選都正確 */
    uint8_t rd_tx[5] = { (uint8_t)(ADS_CMD_RREG | (0u << 2) | 3u), 0, 0, 0, 0 };
    uint8_t rd_rx[5];
    ERR_CHECK(spi_dev_xfer(d, rd_tx, rd_rx, 5u));
    for (int i = 0; i < 4; i++) {
        if (rd_rx[i + 1] != k_cfg[i]) {
            return ERR_HW;
        }
    }
    cmd = ADS_CMD_START;
    return spi_dev_xfer(d, &cmd, NULL, 1u);
}

err_t ads1220_read_ratio(spi_dev_t *d, float *ratio, uint32_t timeout_ms)
{
    TickType_t start = xTaskGetTickCount();
    while (board_pin_read(ADS_DRDY_PORT, ADS_DRDY_PIN)) {       /* DRDY 低電位 = 有新資料 */
        if ((xTaskGetTickCount() - start) >= pdMS_TO_TICKS(timeout_ms)) {
            return ERR_TIMEOUT;
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    uint8_t tx[4] = { ADS_CMD_RDATA, 0, 0, 0 };
    uint8_t rx[4];
    ERR_CHECK(spi_dev_xfer(d, tx, rx, 4u));
    int32_t code = ((int32_t)rx[1] << 16) | ((int32_t)rx[2] << 8) | rx[3];
    if (code & 0x800000) {
        code -= 0x1000000;              /* 24-bit 二補數 */
    }
    *ratio = (float)code / 8388608.0f;
    return ERR_OK;
}
