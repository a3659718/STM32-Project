/**
 * @file    monitor.h
 * @brief   電源、TEC 電流、散熱片溫度、主機心跳、任務 stack、CPU 負載監控；每秒送遙測。
 */
#ifndef MONITOR_H
#define MONITOR_H

#include <stdint.h>
#include "proto_defs.h"

void     monitor_init(void);
void     monitor_task(void *arg);
uint32_t monitor_warns(void);

/** 填 GET_STATUS / TELEM 共用的狀態結構（任何任務可呼叫） */
void     monitor_fill_status(pl_status_t *st);

/** cmd_dispatch 收到 PING 時呼叫 */
void     monitor_host_ping(void);

#endif /* MONITOR_H */
