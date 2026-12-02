/**
 * @file    err.h
 * @brief   韌體內部統一錯誤碼。0 = 成功，負值 = 失敗。
 *          對 PC 回 NAK 時由 cmd_dispatch 轉成 proto_defs.h 的 nak_code_t。
 */
#ifndef ERR_H
#define ERR_H

typedef enum {
    ERR_OK       = 0,
    ERR_TIMEOUT  = -1,   /* 等待逾時（I²C、SPI、狀態輪詢、mutex） */
    ERR_IO       = -2,   /* 匯流排錯誤：NACK、仲裁失敗、DMA 錯誤 */
    ERR_PARAM    = -3,   /* 參數超出範圍 */
    ERR_STATE    = -4,   /* 目前系統狀態不允許此操作 */
    ERR_BUSY     = -5,   /* 資源忙碌（例如通道正在掃頻） */
    ERR_CRC      = -6,   /* CRC 不符 */
    ERR_NOMEM    = -7,   /* 緩衝區或佇列已滿 */
    ERR_HW       = -8,   /* 硬體回應異常（晶片無回應、感測器開短路） */
    ERR_ABORTED  = -9,   /* 被使用者或故障中止 */
} err_t;

#define ERR_CHECK(expr) do { err_t _e = (expr); if (_e != ERR_OK) return _e; } while (0)

#endif /* ERR_H */
