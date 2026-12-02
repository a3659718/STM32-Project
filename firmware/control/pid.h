/**
 * @file    pid.h
 * @brief   離散 PID（微分作用在量測值、積分 anti-windup、輸出限幅）。純邏輯。
 */
#ifndef PID_H
#define PID_H

#include <stdbool.h>

typedef struct {
    float kp, ki, kd;          /* ki 單位 1/s，kd 單位 s */
    float out_min, out_max;
    bool  anti_windup;         /* 輸出飽和且誤差同向時停止積分 */
    /* 內部狀態 */
    float integ;
    float prev_pv;
    bool  has_prev;
    float last_out;
} pid_ctrl_t;

void  pid_init(pid_ctrl_t *p, float kp, float ki, float kd, float out_min, float out_max);
void  pid_reset(pid_ctrl_t *p);
float pid_step(pid_ctrl_t *p, float setpoint, float pv, float dt_s);

#endif /* PID_H */
