#include "handle_cmd.h"
#include "audio.h"
#include "voice_client.h"
#include "my_can.h"
#include <assert.h>
#include <string.h>

static void led_to_on();
static void led_to_off();
static void led_to_middle();
static void led_to_high();
static void motor_to_on();
static void motor_to_off();
static void motor_to_middle();
static void motor_to_high();
static void volume_to_high();
static void volume_to_default();
static void volume_to_middle();
static void volume_to_close();
static void voice_to_female();
static void voice_to_male();
static void voice_to_hk();
static void voice_to_en();

static Cmd_t cmd_gear[GEAR_TOTAL]={
    {"led_on",led_to_on},
    {"led_off",led_to_off},
    {"led_middle",led_to_middle},
    {"led_high",led_to_high},
    {"motor_on",motor_to_on},
    {"motor_off",motor_to_off},
    {"motor_middle",motor_to_middle},
    {"motor_high",motor_to_high},
    {"volume_high",volume_to_high},
    {"volume_default",volume_to_default},
    {"volume_middle",volume_to_middle},
    {"volume_close",volume_to_close},
    {"voice_female",voice_to_female},
    {"voice_male",voice_to_male},
    {"voice_hk",voice_to_hk},
    {"voice_en_us",voice_to_en},
};

/* led and motor are handled by can(stm32) */
//--- led(stm32) ---
static void led_to_on(){
    assert(node_led.can_flag == true);
    can_send_pending(&node_led,GEAR_DEFAULT_T);
}
static void led_to_off(){
    assert(node_led.can_flag == true);
    can_send_pending(&node_led,GEAR_CLOSE_T);
}
static void led_to_middle(){
    assert(node_led.can_flag == true);
    can_send_pending(&node_led,GEAR_MIDDLE_T);
}
static void led_to_high(){
    assert(node_led.can_flag == true);
    can_send_pending(&node_led,GEAR_MAX_T);
}
//--- motor(stm32) ---
static void motor_to_on(){
    assert(node_motor.can_flag == true);
    can_send_pending(&node_motor,GEAR_DEFAULT_T);
}
static void motor_to_off(){
    assert(node_motor.can_flag == true);
    can_send_pending(&node_motor,GEAR_CLOSE_T);
}
static void motor_to_middle(){
    assert(node_motor.can_flag == true);
    can_send_pending(&node_motor,GEAR_MIDDLE_T);
}
static void motor_to_high(){
    assert(node_motor.can_flag == true);
    can_send_pending(&node_motor,GEAR_MAX_T);
}

/* volume and voice are handled by local mcu(esp32) */
//--- volume(esp32) ---
static void volume_to_high(){
    spk_set_volume(VOLUME_MAX);
    node_volume.state=VOLUME_MAX_T;
}

static void volume_to_default(){
    spk_set_volume(VOLUME_DEFAULT);
    node_volume.state=VOLUME_DEFAULT_T;
}

static void volume_to_middle(){
    spk_set_volume(VOLUME_MIDDLE);
    node_volume.state=VOLUME_MIDDLE_T;
}

static void volume_to_close(){
    spk_set_volume(VOLUME_CLOSE);
    node_volume.state=VOLUME_CLOSE_T;
}

//--- voice(esp32) ---
static void voice_to_female(){
    vocal_line_set(STD_CHINESE_FM_MODEL);
    node_voice.state=STD_CHINESE_FM_MODEL;
}

static void voice_to_male(){
    vocal_line_set(STD_CHINESE_M_MODEL);
    node_voice.state=STD_CHINESE_M_MODEL;
}

static void voice_to_hk(){
    vocal_line_set(CONTONESE_MODEL);
    node_voice.state=CONTONESE_MODEL;
}

static void voice_to_en(){
    vocal_line_set(ENGLISH_M_MODEL);
    node_voice.state=ENGLISH_M_MODEL;
}


bool handle_cmd(char *cmd){
    for(int i=0;i<GEAR_TOTAL;i++){
        if(strcmp(cmd,cmd_gear[i].cmd)==0){
            cmd_gear[i].func();
            return true;
        }
    }
    return false;
}