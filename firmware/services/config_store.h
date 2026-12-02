/**
 * @file    config_store.h
 * @brief   參數與校正資料存放在 Flash Sector 2/3（各 16 KB），兩份輪替寫入。
 *
 * 寫入流程：寫到「目前沒在用」的那個 sector，seq + 1。斷電最多只損失這一次修改。
 * 抹除 16 KB sector 會讓 CPU 停頓約 0.25–0.5 s（程式也在 Flash 上執行），
 * 因此只允許在 TEC 關閉且沒有掃頻時儲存（由 config_save 檢查）。
 */
#ifndef CONFIG_STORE_H
#define CONFIG_STORE_H

#include <stdint.h>
#include <stdbool.h>
#include "err.h"
#include "tec_logic.h"

#define CONFIG_CALIB_MAX 8192u   /* PC 寫入的校正 blob（GF 與相位曲線），MCU 不解讀 */

typedef struct {
    uint32_t    serial;
    float       pid_kp, pid_ki, pid_kd;
    steinhart_t ntc_sample;       /* 樣品載台 NTC 係數 */
    steinhart_t ntc_heatsink;
    float       t_min_c, t_max_c;
    uint8_t     keep_tec_on_host_loss;   /* 1 = PC 斷線時維持溫控 */
    uint8_t     sweep_requires_tec;      /* 1 = 必須 READY 才能掃頻 */
    uint8_t     reserved[2];
    float       z_calib_chip_temp_c[2];  /* 校正時 AD5933 晶片溫度，偏離太多時提醒重校 */
    uint16_t    calib_len;
    uint16_t    calib_version;
    uint8_t     calib[CONFIG_CALIB_MAX];
} config_t;

/** 開機時載入；兩份都無效時套用預設值，回傳 false */
bool  config_load(void);

/** RAM 中的工作副本，修改後呼叫 config_save() 才會寫入 Flash */
config_t *config_get(void);

err_t config_save(void);
void  config_defaults(config_t *c);

#endif /* CONFIG_STORE_H */
