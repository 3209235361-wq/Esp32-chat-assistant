#ifndef __MONITOR_H__
#define __MONITOR_H__

#define MOTOR_AIN1 8
#define MOTOR_AIN2 9
#define MOTOR_PWMA 10
#define MOTOR_PWM_FREQ 10000

extern int motor_state[4];
extern char *motor_str_state[4];
extern int monitor_init_err_cnt;
// void Monitor_Init(void);
// void motor_set_speed(int speed);

#endif