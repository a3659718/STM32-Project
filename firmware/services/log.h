/**
 * @file    log.h
 * @brief   非阻塞日誌：任務中呼叫 LOG_x() 只是把字串放進佇列，由 tLog 送到 USB（PT_LOG）與 UART2。
 *          不可在 ISR 中使用。佇列滿時丟棄並計數。
 */
#ifndef LOG_H
#define LOG_H

#include <stdint.h>

typedef enum { LOG_LVL_DEBUG = 0, LOG_LVL_INFO, LOG_LVL_WARN, LOG_LVL_ERROR } log_level_t;

void log_init(void);
void log_printf(log_level_t lvl, const char *fmt, ...);
void log_task(void *arg);
uint32_t log_dropped(void);

#define LOG_D(...) log_printf(LOG_LVL_DEBUG, __VA_ARGS__)
#define LOG_I(...) log_printf(LOG_LVL_INFO,  __VA_ARGS__)
#define LOG_W(...) log_printf(LOG_LVL_WARN,  __VA_ARGS__)
#define LOG_E(...) log_printf(LOG_LVL_ERROR, __VA_ARGS__)

#endif /* LOG_H */
