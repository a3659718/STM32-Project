#include "timebase.h"

static volatile uint32_t s_high;

void timebase_start(void)
{
    s_high = 0u;
    __HAL_TIM_SET_COUNTER(&htim2, 0u);
    __HAL_TIM_CLEAR_FLAG(&htim2, TIM_FLAG_UPDATE);
    HAL_TIM_Base_Start_IT(&htim2);       /* CubeMX：Prescaler = 99（100 MHz → 1 MHz），Period = 0xFFFFFFFF */
}

void timebase_tim_irq(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM2) {
        s_high++;
    }
}

uint64_t time_now_us(void)
{
    uint32_t hi1, hi2, lo;
    do {
        hi1 = s_high;
        lo  = __HAL_TIM_GET_COUNTER(&htim2);
        hi2 = s_high;
    } while (hi1 != hi2);
    /* 在中斷關閉時呼叫：計數器已回繞但溢位中斷尚未執行 → 手動補一 */
    if (__HAL_TIM_GET_FLAG(&htim2, TIM_FLAG_UPDATE) && lo < 0x80000000u) {
        hi1++;
    }
    return ((uint64_t)hi1 << 32) | lo;
}

uint32_t time_now_ms(void)
{
    return (uint32_t)(time_now_us() / 1000u);
}
