#include "frame.h"
#include "crc.h"
#include <string.h>

static void put_u16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static uint16_t get_u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

size_t frame_encode(uint8_t *out, size_t cap, uint8_t type, uint16_t seq,
                    const void *payload, uint16_t len)
{
    size_t total = (size_t)FRAME_OVERHEAD + len;
    if (out == NULL || cap < total || len > FRAME_MAX_PAYLOAD_ENCODE) {
        return 0;
    }
    out[0] = PROTO_SYNC0;
    out[1] = PROTO_SYNC1;
    out[2] = PROTO_VERSION;
    out[3] = type;
    put_u16(&out[4], seq);
    put_u16(&out[6], len);
    if (len > 0 && payload != NULL) {
        memcpy(&out[PROTO_HDR_LEN], payload, len);
    }
    uint16_t crc = crc16_ccitt(&out[2], (size_t)(PROTO_HDR_LEN - 2) + len);
    put_u16(&out[PROTO_HDR_LEN + len], crc);
    return total;
}

void frame_parser_init(frame_parser_t *p)
{
    memset(p, 0, sizeof(*p));
    p->need = 1;
}

/* 找第一個可能的 sync 起點：A5 5A，或緩衝最後一個 byte 是 A5（另一半還沒到） */
static size_t find_sync(const uint8_t *b, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (b[i] == PROTO_SYNC0 && (i + 1 == n || b[i + 1] == PROTO_SYNC1)) {
            return i;
        }
    }
    return n;
}

static void drop_front(frame_parser_t *p, size_t k)
{
    if (k >= p->pos) {
        p->pos = 0;
        return;
    }
    memmove(p->buf, p->buf + k, p->pos - k);
    p->pos -= k;
}

/* 依目前緩衝內容決定：交付封包、丟棄雜訊，或設定還需要多少 byte。迴圈取代遞迴。 */
static void evaluate(frame_parser_t *p, frame_cb_t cb, void *ctx)
{
    for (;;) {
        size_t k = find_sync(p->buf, p->pos);
        drop_front(p, k);
        if (p->pos == 0) {
            p->need = 1;
            return;
        }
        if (p->pos < PROTO_HDR_LEN) {
            p->need = PROTO_HDR_LEN;
            return;
        }
        uint8_t  ver = p->buf[2];
        uint16_t len = get_u16(&p->buf[6]);
        if (ver != PROTO_VERSION || len > FRAME_PARSER_MAX_PAYLOAD) {
            p->hdr_err++;
            drop_front(p, 1);           /* 假 sync，從下一個 byte 再找 */
            continue;
        }
        size_t total = (size_t)FRAME_OVERHEAD + len;
        if (p->pos < total) {
            p->need = total;
            return;
        }
        uint16_t want = get_u16(&p->buf[PROTO_HDR_LEN + len]);
        uint16_t got  = crc16_ccitt(&p->buf[2], (size_t)(PROTO_HDR_LEN - 2) + len);
        if (want == got) {
            frame_t f;
            f.type    = p->buf[3];
            f.seq     = get_u16(&p->buf[4]);
            f.len     = len;
            f.payload = &p->buf[PROTO_HDR_LEN];
            p->frames_ok++;
            if (cb != NULL) {
                cb(ctx, &f);
            }
            drop_front(p, total);
        } else {
            p->crc_err++;
            drop_front(p, 1);           /* 封包內可能藏著下一個真正的 sync */
        }
    }
}

void frame_parser_push(frame_parser_t *p, const uint8_t *data, size_t len,
                       frame_cb_t cb, void *ctx)
{
    for (size_t i = 0; i < len; i++) {
        p->buf[p->pos++] = data[i];
        if (p->pos >= p->need) {
            evaluate(p, cb, ctx);
        }
    }
}
