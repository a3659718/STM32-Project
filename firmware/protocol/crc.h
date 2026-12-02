/**
 * @file    crc.h
 * @brief   CRC16-CCITT（封包）與 CRC32（韌體映像、設定區）。純邏輯，可在 PC 上測試。
 */
#ifndef CRC_H
#define CRC_H

#include <stdint.h>
#include <stddef.h>

/** CRC16-CCITT-FALSE：poly 0x1021，init 0xFFFF，不反射。"123456789" → 0x29B1 */
uint16_t crc16_ccitt(const uint8_t *data, size_t len);
uint16_t crc16_ccitt_update(uint16_t crc, const uint8_t *data, size_t len);

/** CRC32（IEEE 802.3，與 zlib 相同）。"123456789" → 0xCBF43926 */
uint32_t crc32_ieee(const uint8_t *data, size_t len);
uint32_t crc32_ieee_update(uint32_t crc, const uint8_t *data, size_t len);

#endif /* CRC_H */
