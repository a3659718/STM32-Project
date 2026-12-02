#include "tec_logic.h"
#include <math.h>

/* ---------- ramp ---------- */
void ramp_reset(ramp_t *r, float value, float rate_per_s)
{
    r->value = value;
    r->rate_per_s = rate_per_s;
}

float ramp_step(ramp_t *r, float target, float dt_s)
{
    float max_step = r->rate_per_s * dt_s;
    float d = target - r->value;
    if (d > max_step) {
        d = max_step;
    } else if (d < -max_step) {
        d = -max_step;
    }
    r->value += d;
    return r->value;
}

/* ---------- stable ---------- */
void stable_init(stable_t *s, float band, uint32_t hold_ms)
{
    s->band = band;
    s->hold_ms = hold_ms;
    s->elapsed_ms = 0u;
    s->stable = false;
}

bool stable_update(stable_t *s, float err, uint32_t dt_ms)
{
    if (fabsf(err) < s->band) {
        if (s->elapsed_ms < s->hold_ms) {
            s->elapsed_ms += dt_ms;
        }
    } else {
        s->elapsed_ms = 0u;
    }
    s->stable = (s->elapsed_ms >= s->hold_ms);
    return s->stable;
}

/* ---------- runaway ---------- */
void runaway_init(runaway_t *r, float u_thresh, uint32_t window_ms, float min_delta, float min_err)
{
    r->u_thresh = u_thresh;
    r->window_ms = window_ms;
    r->min_delta = min_delta;
    r->min_err = min_err;
    runaway_reset(r);
}

void runaway_reset(runaway_t *r)
{
    r->dir = 0;
    r->run_ms = 0u;
    r->t_ref = 0.0f;
}

bool runaway_update(runaway_t *r, float u, float temp, float err, uint32_t dt_ms)
{
    int8_t dir = (u > r->u_thresh) ? 1 : (u < -r->u_thresh ? -1 : 0);
    if (dir == 0 || dir != r->dir) {
        /* 輸出不夠大或換方向：重新開始累計 */
        r->dir = dir;
        r->run_ms = 0u;
        r->t_ref = temp;
        return false;
    }
    r->run_ms += dt_ms;
    if (r->run_ms < r->window_ms) {
        return false;
    }
    /* 一個視窗結束：檢查溫度有沒有往要求的方向走 */
    float moved = (float)dir * (temp - r->t_ref);
    bool tripped = (fabsf(err) > r->min_err) && (moved < r->min_delta);
    r->run_ms = 0u;
    r->t_ref = temp;
    return tripped;
}

/* ---------- NTC ---------- */
ntc_status_t ntc_check(float ratio, float open_th, float short_th)
{
    if (ratio > open_th) {
        return NTC_OPEN;
    }
    if (ratio < short_th) {
        return NTC_SHORT;
    }
    return NTC_OK;
}

float ntc_ratio_to_ohm(float ratio, float r_ref)
{
    if (ratio >= 1.0f) {
        return INFINITY;
    }
    return r_ref * ratio / (1.0f - ratio);
}

float ntc_ohm_to_c(float r_ohm, const steinhart_t *k)
{
    float ln_r = logf(r_ohm);
    float inv_t = k->a + k->b * ln_r + k->c * ln_r * ln_r * ln_r;
    return 1.0f / inv_t - 273.15f;
}
