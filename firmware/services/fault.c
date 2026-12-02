#include "fault.h"
#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
#include <string.h>

#define RECORD_MAGIC 0x545A4652u   /* "TZFR" */

#if defined(__GNUC__)
__attribute__((section(".noinit")))
#endif
static fault_record_t s_rec;

static reset_cause_t s_cause;

static void copy_name(char *dst, size_t cap, const char *src)
{
    size_t i = 0;
    if (src != NULL) {
        for (; i + 1 < cap && src[i] != '\0'; i++) {
            dst[i] = src[i];
        }
    }
    dst[i] = '\0';
}

void fault_boot_init(void)
{
    uint32_t csr = RCC->CSR;
    if (csr & RCC_CSR_LPWRRSTF)      s_cause = RST_LOW_POWER;
    else if (csr & RCC_CSR_WWDGRSTF) s_cause = RST_WWDG;
    else if (csr & RCC_CSR_IWDGRSTF) s_cause = RST_IWDG;
    else if (csr & RCC_CSR_SFTRSTF)  s_cause = RST_SOFTWARE;
    else if (csr & RCC_CSR_PORRSTF)  s_cause = RST_POWER_ON;    /* POR 時 BOR 旗標也會設，先判斷 POR */
    else if (csr & RCC_CSR_BORRSTF)  s_cause = RST_BROWNOUT;
    else if (csr & RCC_CSR_PINRSTF)  s_cause = RST_PIN;
    else                             s_cause = RST_UNKNOWN;
    __HAL_RCC_CLEAR_RESET_FLAGS();

    if (s_rec.magic != RECORD_MAGIC || s_cause == RST_POWER_ON || s_cause == RST_BROWNOUT) {
        memset(&s_rec, 0, sizeof(s_rec));      /* 斷電後 RAM 內容不可信 */
        s_rec.magic = RECORD_MAGIC;
    }
    s_rec.reset_count++;
    s_rec.reset_cause = (uint8_t)s_cause;
    s_rec.boot_request = 0u;
    /* hardfault_valid / missing_hb 保留到 GET_INFO 讀走；下次 POR 才清 */
}

const fault_record_t *fault_record(void) { return &s_rec; }
reset_cause_t fault_reset_cause(void)    { return s_cause; }

void fault_note_missing_hb(uint32_t bits)
{
    s_rec.missing_hb = bits;
}

void fault_note_stack_overflow(const char *task_name)
{
    copy_name(s_rec.overflow_task, sizeof(s_rec.overflow_task), task_name);
}

void fault_hardfault_c(uint32_t *sp)
{
    /* 例外堆疊框：r0 r1 r2 r3 r12 lr pc xpsr */
    s_rec.hf_lr    = sp[5];
    s_rec.hf_pc    = sp[6];
    s_rec.hf_psr   = sp[7];
    s_rec.hf_cfsr  = SCB->CFSR;
    s_rec.hf_hfsr  = SCB->HFSR;
    s_rec.hf_mmfar = SCB->MMFAR;
    s_rec.hf_bfar  = SCB->BFAR;
    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED) {
        copy_name(s_rec.hf_task, sizeof(s_rec.hf_task), pcTaskGetName(NULL));
    }
    s_rec.hardfault_valid = 1u;
    HAL_GPIO_WritePin(TEC_EN_PORT, TEC_EN_PIN, GPIO_PIN_RESET);   /* 先關 TEC 再重置 */
    NVIC_SystemReset();
}

void fault_reboot_to_bootloader(void)
{
    s_rec.boot_request = FAULT_BOOT_REQUEST_MAGIC;
    HAL_GPIO_WritePin(TEC_EN_PORT, TEC_EN_PIN, GPIO_PIN_RESET);
    NVIC_SystemReset();
}

/* HardFault 入口：判斷用的是 MSP 還是 PSP，把堆疊框位址交給 C 函式。
 * CubeMX 的 stm32f4xx_it.c 也會產生 HardFault_Handler，需在 NVIC 設定取消產生（見 README）。 */
#if defined(__GNUC__) && defined(__arm__)
__attribute__((naked)) void HardFault_Handler(void)
{
    __asm volatile(
        "tst lr, #4        \n"
        "ite eq            \n"
        "mrseq r0, msp     \n"
        "mrsne r0, psp     \n"
        "b fault_hardfault_c \n");
}
#endif
