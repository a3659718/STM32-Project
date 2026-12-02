/**
 * @file    frame.h
 * @brief   封包編碼與串流解析。純邏輯、無 RTOS 相依，可在 PC 上單元測試。
 *
 * 解析器特性：
 *  - 任意切段餵入（USB 一次給幾個 byte 都可以）
 *  - CRC 錯、版本錯、長度超限時，從下一個 byte 重新找 sync，不會整段丟失
 *  - 不使用遞迴，最壞情況執行時間與緩衝大小成正比
 */
#ifndef FRAME_H
#define FRAME_H

#include <stdint.h>
#include <stddef.h>
#include "proto_defs.h"

#ifndef FRAME_PARSER_MAX_PAYLOAD
#define FRAME_PARSER_MAX_PAYLOAD 256   /* MCU 只收指令，256 足夠（含 CALIB_WRITE 128 B 分段） */
#endif

#ifndef FRAME_MAX_PAYLOAD_ENCODE
#define FRAME_MAX_PAYLOAD_ENCODE 1024  /* MCU 送出的封包上限（ZPOINT 32 點 = 770 B） */
#endif

#define FRAME_OVERHEAD   (PROTO_HDR_LEN + PROTO_CRC_LEN)

typedef struct {
    uint8_t        type;
    uint16_t       seq;
    uint16_t       len;
    const uint8_t *payload;   /* 只在 callback 期間有效 */
} frame_t;

typedef void (*frame_cb_t)(void *ctx, const frame_t *f);

typedef struct {
    uint8_t  buf[FRAME_OVERHEAD + FRAME_PARSER_MAX_PAYLOAD];
    size_t   pos;
    size_t   need;            /* 緩衝累積到這個長度才需要重新評估 */
    uint32_t frames_ok;
    uint32_t crc_err;
    uint32_t hdr_err;         /* 版本不符或長度超限 */
} frame_parser_t;

/** 編碼一個封包到 out。回傳總長度；cap 不夠時回傳 0。 */
size_t frame_encode(uint8_t *out, size_t cap, uint8_t type, uint16_t seq,
                    const void *payload, uint16_t len);

void frame_parser_init(frame_parser_t *p);

/** 餵入任意長度資料；每解出一個完整且 CRC 正確的封包就呼叫一次 cb。 */
void frame_parser_push(frame_parser_t *p, const uint8_t *data, size_t len,
                       frame_cb_t cb, void *ctx);

#endif /* FRAME_H */
