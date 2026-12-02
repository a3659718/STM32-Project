/**
 * @file    app_main.h
 * @brief   應用程式進入點：建立所有物件與任務。
 *
 * 呼叫位置：CubeMX 產生的 freertos.c → MX_FREERTOS_Init() 的 USER CODE BEGIN RTOS_THREADS 區塊，
 * 也就是所有 MX_xxx_Init() 之後、osKernelStart() 之前。
 */
#ifndef APP_MAIN_H
#define APP_MAIN_H

#include <stddef.h>
#include <stdint.h>
#include "FreeRTOS.h"
#include "task.h"
#include "spi_bus.h"

typedef struct {
    TaskHandle_t handle;
    uint16_t     stack_words;
    const char  *name;
} app_task_t;

void       app_init(void);
size_t     app_tasks(const app_task_t **out);
spi_dev_t *app_spi_ads(void);
spi_dev_t *app_spi_dac(void);

#endif /* APP_MAIN_H */
