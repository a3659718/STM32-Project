/**
 * @file    tec_logic.h
 * @brief   TEC 溫控的純邏輯：設定值斜率限制、穩定判定、熱失控偵測、NTC 換算。
 *          全部不碰硬體，可在 PC 上單元測試。
 */
#ifndef TEC_LOGIC_H
#define TEC_LOGIC_H

#include <stdint.h>
#include <stdbool.h>

/* ---------- 設定值斜率限制 ---------- */
typedef struct {
    float value;
    float rate_per_s;
} ramp_t;

void  ramp_reset(ramp_t *r, float value, float rate_per_s);
float ramp_step(ramp_t *r, float target, float dt_s);

/* ---------- 穩定判定：|誤差| < band 持續 hold_ms → stable ---------- */
typedef struct {
    float    band;
    uint32_t hold_ms;
    uint32_t elapsed_ms;
    bool     stable;
} stable_t;

void stable_init(stable_t *s, float band, uint32_t hold_ms);
bool stable_update(stable_t *s, float err, uint32_t dt_ms);

/* ---------- 熱失控：輸出持續同向大於門檻，溫度卻沒往該方向移動 ---------- */
typedef struct {
    float    u_thresh;
    uint32_t window_ms;
    float    min_delta;
    float    min_err;
    /* 內部狀態 */
    int8_t   dir;          /* +1 加熱、-1 冷卻、0 未累計 */
    uint32_t run_ms;
    float    t_ref;
} runaway_t;

void runaway_init(runaway_t *r, float u_thresh, uint32_t window_ms, float min_delta, float min_err);
void runaway_reset(runaway_t *r);
/** @return true = 判定熱失控 */
bool runaway_update(runaway_t *r, float u, float temp, float err, uint32_t dt_ms);

/* ---------- NTC ---------- */
typedef enum { NTC_OK = 0, NTC_OPEN, NTC_SHORT } ntc_status_t;

typedef struct { float a, b, c; } steinhart_t;   /* 1/T = a + b·ln R + c·(ln R)^3 */

/** 比例式量測：NTC 在下臂、R_ref 在上臂，ratio = V_ntc / V_exc */
ntc_status_t ntc_check(float ratio, float open_th, float short_th);
float ntc_ratio_to_ohm(float ratio, float r_ref);
float ntc_ohm_to_c(float r_ohm, const steinhart_t *k);

#endif /* TEC_LOGIC_H */
