#ifndef __MY_CAN_H__
#define __MY_CAN_H__

#include <stdint.h>
#include "esp_err.h"
#include "driver/twai.h"

/* transmit message format */
// identifier: DEVICE_ID
// data_length_code: 2
// data: <device_number>, <gear>

/* receive message format */
// identifier: IDENTICAL_ACK_ID
// data_length_code: 3
// data: <ack>, <device_number>, <gear>


/* gear can be modified */
#define GEAR_NUMBER 4
#define GEAR_MAX 255
#define GEAR_DEFAULT 200
#define GEAR_MIDDLE 128
#define GEAR_CLOSE 0
extern int devices_gear[GEAR_NUMBER];

/* device numbers can be modified */
#define DEVICE_NUMBER 2

/* device id and ack can be modified */
#define MOTOR_ID 0x100
#define LED_ID 0x101

#define IDENTICAL_ACK_ID 0x200
#define MOTOR_ACK 0x20
#define LED_ACK 0x21

/* index */
enum device_index{  
    MOTOR_NUMBER,
    LED_NUMBER,
};
enum device_gear_index{
    GEAR_CLOSE_T,
    GEAR_MIDDLE_T,
    GEAR_DEFAULT_T,
    GEAR_MAX_T,
};

typedef struct ack_info{
    uint32_t ack_id;
    uint8_t ack;
    uint8_t device_number;
    const char *device_name;
}Ack_Info;

extern void can_ack_cb(void (*cb)(uint8_t device_number,uint8_t gear));
extern int my_can_init_err_cnt;
void My_Can_Init(void);
esp_err_t My_Can_Transmit(twai_message_t *tx_msg);
esp_err_t My_Can_Receive(twai_message_t *rx_msg,uint32_t timeout_ms);
esp_err_t can_send_device(uint32_t can_id,uint8_t device_number,uint8_t gear);
esp_err_t can_receive_ack(twai_message_t *msg,uint32_t timeout_ms);
void my_can_poll(void);

#endif