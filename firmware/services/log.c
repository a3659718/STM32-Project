#include "log.h"
#include "app_config.h"
#include "board.h"
#include "timebase.h"
#include "usb_link.h"
#include "FreeRTOS.h"
#include "queue.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    uint32_t t_ms;
    uint8_t  lvl;
    char     text[LOG_LINE_MAX];
} log_item_t;

static QueueHandle_t s_q;
static StaticQueue_t s_q_buf;
static uint8_t       s_q_storage[LOG_QUEUE_DEPTH * sizeof(log_item_t)];
static uint32_t      s_dropped;

void log_init(void)
{
    s_q = xQueueCreateStatic(LOG_QUEUE_DEPTH, sizeof(log_item_t), s_q_storage, &s_q_buf);
}

void log_printf(log_level_t lvl, const char *fmt, ...)
{
    log_item_t it;
    it.t_ms = time_now_ms();
    it.lvl = (uint8_t)lvl;
    va_list ap;
    va_start(ap, fmt);
    (void)vsnprintf(it.text, sizeof(it.text), fmt, ap);
    va_end(ap);
    if (s_q == NULL || xQueueSend(s_q, &it, 0) != pdTRUE) {
        s_dropped++;
    }
}

uint32_t log_dropped(void) { return s_dropped; }

void log_task(void *arg)
{
    (void)arg;
    static const char k_lvl[] = "DIWE";
    log_item_t it;
    char line[LOG_LINE_MAX + 24];
    for (;;) {
        if (xQueueReceive(s_q, &it, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        int n = snprintf(line, sizeof(line), "%lu %c %s\r\n",
                         (unsigned long)it.t_ms, k_lvl[it.lvl & 3u], it.text);
        if (n <= 0) {
            continue;
        }
        if (n > (int)sizeof(line) - 1) {
            n = (int)sizeof(line) - 1;
        }
        (void)HAL_UART_Transmit(&huart2, (uint8_t *)line, (uint16_t)n, 20u);
        if (usb_link_connected()) {
            (void)usb_link_send(PT_LOG, USB_SEQ_AUTO, line, (uint16_t)(n - 2), USB_TX_TIMEOUT_MS);
        }
    }
}
