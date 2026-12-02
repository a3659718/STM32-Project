/**
 * @file    stream.h
 * @brief   量測點與事件的送出佇列，由 tStreamTx 打包送到 PC。
 *
 * 生產端（tZ1/tZ2/tTec/tMonitor）一律非阻塞：佇列滿就丟棄並計數，量測與溫控絕不因 USB 慢而被卡住。
 * 事件優先於量測點送出。
 */
#ifndef STREAM_H
#define STREAM_H

#include <stdint.h>
#include "err.h"
#include "proto_defs.h"

void  stream_init(void);
err_t stream_push_point(const z_point_t *pt);
err_t event_post(uint8_t code, uint32_t data, int32_t aux);
void  stream_task(void *arg);

uint32_t stream_point_overflow(void);
uint32_t stream_event_overflow(void);

#endif /* STREAM_H */
