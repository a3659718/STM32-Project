/**
 * @file    ads1220.h
 * @brief   ADS1220 24-bit ADC：比例式量測 NTC。
 *
 * 電路假設：激發電壓同時接 REFP0/REFN0 與分壓上端，NTC 在下臂，AIN0/AIN1 量 NTC 兩端。
 * 讀值 ratio = V_ntc / V_ref，參考電壓漂移自動抵消。
 */
#ifndef ADS1220_H
#define ADS1220_H

#include "spi_bus.h"

err_t ads1220_init(spi_dev_t *d);

/** 等 DRDY（最多 timeout_ms）後讀一筆，回傳 ratio（-1 ~ +1） */
err_t ads1220_read_ratio(spi_dev_t *d, float *ratio, uint32_t timeout_ms);

#endif /* ADS1220_H */
