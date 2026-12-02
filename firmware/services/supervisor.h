/**
 * @file    supervisor.h
 * @brief   任務心跳 + 獨立看門狗。每個受監督任務都要在 1 s 內至少呼叫一次 supervisor_heartbeat()。
 */
#ifndef SUPERVISOR_H
#define SUPERVISOR_H

#include <stdint.h>

typedef enum {
    HB_TEC    = 1u << 0,
    HB_Z1     = 1u << 1,
    HB_Z2     = 1u << 2,
    HB_USB_RX = 1u << 3,
    HB_CMD    = 1u << 4,
    HB_TX     = 1u << 5,
    HB_MON    = 1u << 6,
} hb_bit_t;

#define HB_ALL (HB_TEC | HB_Z1 | HB_Z2 | HB_USB_RX | HB_CMD | HB_TX | HB_MON)

void supervisor_init(void);
void supervisor_heartbeat(uint32_t bit);
void supervisor_task(void *arg);

#endif /* SUPERVISOR_H */
