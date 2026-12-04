#include "Monitor.h"
#include "my_can.h"

int motor_state[4]={GEAR_CLOSE,GEAR_MIDDLE,GEAR_DEFAULT,GEAR_MAX};
char *motor_str_state[4]={ "Close","Middle","Default","Max" };

