#include "usb_link.h"
#include "frame.h"
#include "app_config.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "stream_buffer.h"
#include "usbd_cdc_if.h"       /* CDC_Transmit_FS */
#include "usbd_def.h"

extern USBD_HandleTypeDef hUsbDeviceFS;

static StreamBufferHandle_t s_rx;
static StaticStreamBuffer_t s_rx_buf;
static uint8_t              s_rx_storage[USB_RX_STREAM_BYTES + 1];
static uint32_t             s_rx_overflow;

static SemaphoreHandle_t    s_tx_mutex;
static StaticSemaphore_t    s_tx_mutex_buf;
static SemaphoreHandle_t    s_tx_done;
static StaticSemaphore_t    s_tx_done_buf;
static uint8_t              s_tx_frame[FRAME_OVERHEAD + FRAME_MAX_PAYLOAD + 1];
static uint16_t             s_seq[256];         /* 每種封包類型各自的序號 */

void usb_link_init(void)
{
    s_rx = xStreamBufferCreateStatic(USB_RX_STREAM_BYTES, 1, s_rx_storage, &s_rx_buf);
    s_tx_mutex = xSemaphoreCreateMutexStatic(&s_tx_mutex_buf);
    s_tx_done = xSemaphoreCreateBinaryStatic(&s_tx_done_buf);
}

bool usb_link_connected(void)
{
    return hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED;
}

void usb_link_on_rx_isr(const uint8_t *buf, uint32_t len)
{
    BaseType_t woken = pdFALSE;
    size_t n = xStreamBufferSendFromISR(s_rx, buf, len, &woken);
    if (n < len) {
        s_rx_overflow += (uint32_t)(len - n);
    }
    portYIELD_FROM_ISR(woken);
}

void usb_link_on_tx_done_isr(void)
{
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(s_tx_done, &woken);
    portYIELD_FROM_ISR(woken);
}

size_t usb_link_read(uint8_t *buf, size_t max, uint32_t wait_ms)
{
    return xStreamBufferReceive(s_rx, buf, max, pdMS_TO_TICKS(wait_ms));
}

uint32_t usb_link_rx_overflow(void) { return s_rx_overflow; }

err_t usb_link_send(uint8_t type, uint32_t seq, const void *payload, uint16_t len, uint32_t timeout_ms)
{
    if (!usb_link_connected()) {
        return ERR_STATE;
    }
    const TickType_t start = xTaskGetTickCount();
    const TickType_t limit = pdMS_TO_TICKS(timeout_ms);
    /* 優先權較高的任務（tCmd 的 ACK）在 mutex 釋放時會先拿到，自然插隊在資料流前面 */
    if (xSemaphoreTake(s_tx_mutex, pdMS_TO_TICKS(timeout_ms)) != pdTRUE) {
        return ERR_TIMEOUT;
    }
    uint16_t s = (seq == USB_SEQ_AUTO) ? s_seq[type]++ : (uint16_t)seq;
    size_t n = frame_encode(s_tx_frame, sizeof(s_tx_frame) - 1u, type, s, payload, len);
    if (n == 0u) {
        xSemaphoreGive(s_tx_mutex);
        return ERR_PARAM;
    }
    /* 長度剛好是 64 的倍數時，主機會等 ZLP。補一個 0x00：PC 端解析器會當雜訊略過。 */
    if ((n % 64u) == 0u) {
        s_tx_frame[n++] = 0x00;
    }

    err_t result = ERR_TIMEOUT;
    (void)xSemaphoreTake(s_tx_done, 0);
    while ((xTaskGetTickCount() - start) < limit) {   /* 用經過時間比較，tick 回繞也正確 */
        uint8_t st = CDC_Transmit_FS(s_tx_frame, (uint16_t)n);
        if (st == USBD_OK) {
            /* 緩衝會被下一包重用，必須等這包真的送完 */
            TickType_t used = xTaskGetTickCount() - start;
            TickType_t left = (used < limit) ? (limit - used) : 1;
            result = (xSemaphoreTake(s_tx_done, left) == pdTRUE) ? ERR_OK : ERR_TIMEOUT;
            break;
        }
        if (st != USBD_BUSY) {
            result = ERR_IO;
            break;
        }
        vTaskDelay(1);
    }
    xSemaphoreGive(s_tx_mutex);
    return result;
}
