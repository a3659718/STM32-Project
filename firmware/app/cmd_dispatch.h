/**
 * @file    cmd_dispatch.h
 * @brief   tUsbRx：USB 位元組流 → 封包 → 指令佇列；tCmd：執行指令、回 ACK/NAK。
 */
#ifndef CMD_DISPATCH_H
#define CMD_DISPATCH_H

#include <stdint.h>
#include "err.h"
#include "proto_defs.h"

void     cmd_init(void);
void     usb_rx_task(void *arg);
void     cmd_task(void *arg);
uint32_t cmd_frame_crc_errors(void);

/** err_t → NAK 碼（純函式） */
uint8_t  cmd_err_to_nak(err_t e);

#endif /* CMD_DISPATCH_H */
