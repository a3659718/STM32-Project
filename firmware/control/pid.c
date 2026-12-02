#include "pid.h"

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

void pid_init(pid_ctrl_t *p, float kp, float ki, float kd, float out_min, float out_max)
{
    p->kp = kp;
    p->ki = ki;
    p->kd = kd;
    p->out_min = out_min;
    p->out_max = out_max;
    p->anti_windup = true;
    pid_reset(p);
}

void pid_reset(pid_ctrl_t *p)
{
    p->integ = 0.0f;
    p->prev_pv = 0.0f;
    p->has_prev = false;
    p->last_out = 0.0f;
}

float pid_step(pid_ctrl_t *p, float setpoint, float pv, float dt_s)
{
    float err = setpoint - pv;
    /* 微分作用在量測值，避免設定值跳動時產生尖峰 */
    float deriv = (p->has_prev && dt_s > 0.0f) ? -(pv - p->prev_pv) / dt_s : 0.0f;
    p->prev_pv = pv;
    p->has_prev = true;

    float unsat = p->kp * err + p->integ + p->kd * deriv;
    float out = clampf(unsat, p->out_min, p->out_max);

    bool saturated = (out != unsat);
    bool same_dir  = (err > 0.0f && unsat > 0.0f) || (err < 0.0f && unsat < 0.0f);
    if (!(p->anti_windup && saturated && same_dir)) {
        p->integ += p->ki * err * dt_s;
        p->integ = clampf(p->integ, p->out_min, p->out_max);   /* 積分項本身也限幅 */
    }
    p->last_out = out;
    return out;
}
