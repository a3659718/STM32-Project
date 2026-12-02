/**
 * @file    usb_link.h
 * @brief   USB CDC 傳輸層：收（ISR → StreamBuffer）、送（mutex 序列化、等傳完）。
 *
 * 與 CubeMX 產生的 usbd_cdc_if.c 銜接（見 README）：
 *   CDC_Receive_FS()       內呼叫 usb_link_on_rx_isr(Buf, *Len);
 *   CDC_TransmitCplt_FS()  內呼叫 usb_link_on_tx_done_isr();
 *
 * 換成 UART 或 Ethernet 時，只要重寫這個模組，上層不用改。
 */
#ifndef USB_LINK_H
#define USB_LINK_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "err.h"
#include "proto_defs.h"

#define USB_SEQ_AUTO 0xFFFFFFFFu   /* 由 usb_link 依封包類型自動編號 */

void   usb_link_init(void);
bool   usb_link_connected(void);

/** 從接收緩衝讀資料，最多等 wait_ms */
size_t usb_link_read(uint8_t *buf, size_t max, uint32_t wait_ms);

/** 編碼並送出一個封包。seq = USB_SEQ_AUTO 時自動編號；ACK/NAK 請帶指令的 seq。 */
err_t  usb_link_send(uint8_t type, uint32_t seq, const void *payload, uint16_t len, uint32_t timeout_ms);

void   usb_link_on_rx_isr(const uint8_t *buf, uint32_t len);
void   usb_link_on_tx_done_isr(void);

uint32_t usb_link_rx_overflow(void);

#endif /* USB_LINK_H */
