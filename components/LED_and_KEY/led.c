#include "led.h"
#include "my_can.h"

int led_state[4]={GEAR_CLOSE,GEAR_MIDDLE,GEAR_DEFAULT,GEAR_MAX};
char *led_str_state[4]={ "Close","Middle","Default","Max" };
