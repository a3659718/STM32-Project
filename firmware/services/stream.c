#include "stream.h"
#include "usb_link.h"
#include "supervisor.h"
#include "timebase.h"
#include "app_config.h"
#include "FreeRTOS.h"
#include "queue.h"
#include <stdbool.h>
#include <string.h>

#define EVENT_QUEUE_DEPTH 16

static QueueHandle_t s_pts;
static StaticQueue_t s_pts_buf;
static uint8_t       s_pts_storage[POINT_QUEUE_DEPTH * sizeof(z_point_t)];
static QueueHandle_t s_evs;
static StaticQueue_t s_evs_buf;
static uint8_t       s_evs_storage[EVENT_QUEUE_DEPTH * sizeof(pl_event_t)];
static volatile uint32_t s_pt_overflow;
static volatile uint32_t s_ev_overflow;

/* payload：count(1) + reserved(1) + 點陣列 */
static uint8_t s_payload[2 + POINTS_PER_FRAME * sizeof(z_point_t)];

void stream_init(void)
{
    s_pts = xQueueCreateStatic(POINT_QUEUE_DEPTH, sizeof(z_point_t), s_pts_storage, &s_pts_buf);
    s_evs = xQueueCreateStatic(EVENT_QUEUE_DEPTH, sizeof(pl_event_t), s_evs_storage, &s_evs_buf);
}

err_t stream_push_point(const z_point_t *pt)
{
    if (xQueueSend(s_pts, pt, 0) != pdTRUE) {
        s_pt_overflow++;
        return ERR_NOMEM;
    }
    return ERR_OK;
}

err_t event_post(uint8_t code, uint32_t data, int32_t aux)
{
    pl_event_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.ts_us = time_now_us();
    ev.code = code;
    ev.data = data;
    ev.aux = aux;
    if (xQueueSend(s_evs, &ev, 0) != pdTRUE) {
        s_ev_overflow++;
        return ERR_NOMEM;
    }
    return ERR_OK;
}

uint32_t stream_point_overflow(void) { return s_pt_overflow; }
uint32_t stream_event_overflow(void) { return s_ev_overflow; }

static void flush_events(void)
{
    pl_event_t ev;
    while (xQueueReceive(s_evs, &ev, 0) == pdTRUE) {
        (void)usb_link_send(PT_EVENT, USB_SEQ_AUTO, &ev, (uint16_t)sizeof(ev), USB_TX_TIMEOUT_MS);
    }
}

void stream_task(void *arg)
{
    (void)arg;
    uint8_t count = 0u;
    for (;;) {
        supervisor_heartbeat(HB_TX);
        flush_events();

        /* 收集最多 POINTS_PER_FRAME 點；最後一點或 10 ms 沒有新點就送出 */
        z_point_t pt;
        bool got = (xQueueReceive(s_pts, &pt, pdMS_TO_TICKS(10)) == pdTRUE);
        if (got) {
            memcpy(&s_payload[2 + count * sizeof(z_point_t)], &pt, sizeof(pt));
            count++;
        }
        bool flush = (count == POINTS_PER_FRAME) || (!got && count > 0u) ||
                     (got && (pt.flags & ZP_FLAG_LAST));
        if (flush) {
            s_payload[0] = count;
            s_payload[1] = 0u;
            if (usb_link_send(PT_ZPOINT, USB_SEQ_AUTO, s_payload,
                              (uint16_t)(2u + count * sizeof(z_point_t)), USB_TX_TIMEOUT_MS) != ERR_OK) {
                /* PC 沒連或太慢：這批點只會出現在 PC 的缺點檢查裡，MCU 端的掃頻緩衝仍保有完整資料 */
                s_pt_overflow += count;
            }
            count = 0u;
        }
    }
}
