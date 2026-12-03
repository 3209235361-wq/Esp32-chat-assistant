#ifndef __LED_H__
#define __LED_H__

#include "driver/ledc.h"
#include "driver/gpio.h"
#include <stdbool.h>

#define PIN 7
#define LED_PWM_FREQ 1000
#define LED_PWM_TIMER 1
#define LED_PWM_CHANNEL 1

extern int led_init_err_cnt;
extern int led_state[4];
extern char *led_str_state[4];

// void LED_Init(void);
// void Set_Level_LED(uint32_t brightness);

#endif