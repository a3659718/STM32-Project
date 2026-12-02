#include "supervisor.h"
#include "fault.h"
#include "app_config.h"
#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
#include "event_groups.h"

static EventGroupHandle_t s_hb;
static StaticEventGroup_t s_hb_buf;

void supervisor_init(void)
{
    s_hb = xEventGroupCreateStatic(&s_hb_buf);
}

void supervisor_heartbeat(uint32_t bit)
{
    (void)xEventGroupSetBits(s_hb, (EventBits_t)bit);
}

/* 優先權刻意放最低：若高優先權任務把 CPU 吃光，這裡跑不到就不會餵狗 → 系統重置 */
void supervisor_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(SUPERVISOR_PERIOD_MS));
        EventBits_t got = xEventGroupGetBits(s_hb);
        if ((got & HB_ALL) == HB_ALL) {
            (void)xEventGroupClearBits(s_hb, HB_ALL);
            fault_note_missing_hb(0u);
            HAL_IWDG_Refresh(&hiwdg);
        } else {
            /* 不餵狗；IWDG 1 s 逾時前還有約 5 次機會。真的重置時這筆紀錄會留下來。 */
            fault_note_missing_hb((uint32_t)(HB_ALL & ~got));
        }
    }
}
