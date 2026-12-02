/**
 * @file    rtos_hooks.c
 * @brief   FreeRTOS hook 與 run-time stats 計時器。
 *
 * CubeMX 在 freertos.c 產生的同名函式是 __weak，這裡的實作會直接取代它們。
 * FreeRTOSConfig.h 需求見 README。
 */
#include "FreeRTOS.h"
#include "task.h"
#include "board.h"
#include "fault.h"
#include "timebase.h"

/* run-time stats 時間基準：TIM2 1 MHz（已由 timebase_start() 啟動） */
void configureTimerForRunTimeStats(void)
{
}

unsigned long getRunTimeCounterValue(void)
{
    return (unsigned long)(uint32_t)time_now_us();
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    (void)xTask;
    board_pin_write(TEC_EN_PORT, TEC_EN_PIN, false);
    fault_note_stack_overflow(pcTaskName);
    NVIC_SystemReset();
}

void vApplicationMallocFailedHook(void)
{
    /* 啟動後不應該再有動態配置；發生代表設計錯誤，開發期直接停住 */
    board_pin_write(TEC_EN_PORT, TEC_EN_PIN, false);
    configASSERT(0);
}
