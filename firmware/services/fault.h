/**
 * @file    fault.h
 * @brief   重置原因、HardFault 紀錄、看門狗缺心跳紀錄。
 *
 * 紀錄放在 .noinit 區：軟體重置、看門狗重置後仍保留，斷電後才消失。
 * 連結檔需要加入 .noinit 段（見 README「連結檔」）。
 */
#ifndef FAULT_H
#define FAULT_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    RST_UNKNOWN = 0, RST_POWER_ON, RST_PIN, RST_SOFTWARE, RST_IWDG, RST_WWDG, RST_LOW_POWER, RST_BROWNOUT,
} reset_cause_t;

typedef struct {
    uint32_t magic;
    uint16_t reset_count;
    uint8_t  reset_cause;        /* 本次開機的原因 */
    uint8_t  hardfault_valid;    /* 上一次重置前是否發生 HardFault */
    uint32_t hf_pc, hf_lr, hf_psr, hf_cfsr, hf_hfsr, hf_mmfar, hf_bfar;
    char     hf_task[12];
    uint32_t missing_hb;         /* 看門狗重置前，沒回報心跳的任務 bits */
    char     overflow_task[12];  /* stack overflow 的任務名 */
    uint32_t boot_request;       /* 給 bootloader 看的旗標 */
} fault_record_t;

/** 開機第一件事：讀 RCC->CSR 判斷重置原因、整理上一次的紀錄 */
void fault_boot_init(void);

const fault_record_t *fault_record(void);
reset_cause_t fault_reset_cause(void);

void fault_note_missing_hb(uint32_t bits);
void fault_note_stack_overflow(const char *task_name);

/** 由 HardFault_Handler（組語）呼叫，sp 指向例外堆疊框 */
void fault_hardfault_c(uint32_t *sp);

/** 設定 bootloader 旗標並重置 */
void fault_reboot_to_bootloader(void);

#define FAULT_BOOT_REQUEST_MAGIC 0xB007B007u

#endif /* FAULT_H */
