/**
 * @file    dac8551.h
 * @brief   DAC8551 16-bit DAC，輸出接 ADN8834 的 TEC 電流設定輸入。
 *
 * u = -1（最大冷卻）… 0（零電流）… +1（最大加熱）對應 DAC 碼 0 … 32768 … 65535。
 * 實際對應的電流需依 ADN8834 外部電阻校準，校準係數放在 config。
 */
#ifndef DAC8551_H
#define DAC8551_H

#include "spi_bus.h"
#include "dac8551_calc.h"

err_t dac8551_write_code(spi_dev_t *d, uint16_t code);
err_t dac8551_write_u(spi_dev_t *d, float u);   /* 自動限幅到 -1 ~ +1 */

#endif /* DAC8551_H */
