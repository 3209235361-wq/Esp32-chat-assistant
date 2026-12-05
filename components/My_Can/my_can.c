#include "my_can.h"
#include "my_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"


#define CAN_TX_GPIO 15
#define CAN_RX_GPIO 16

char *TAG_CAN="can";
int my_can_init_err_cnt=0;

int devices_gear[GEAR_NUMBER]={GEAR_CLOSE,GEAR_MIDDLE,GEAR_DEFAULT,GEAR_MAX};
static Ack_Info ack_info[DEVICE_NUMBER]={
    {.ack_id=IDENTICAL_ACK_ID,.ack=MOTOR_ACK,.device_number=MOTOR_NUMBER,.device_name="MOTOR"},
    {.ack_id=IDENTICAL_ACK_ID,.ack=LED_ACK,.device_number=LED_NUMBER,.device_name="LED"},
};

// callback function for refreshing the ssd1306 display
static void (*can_cb)(uint8_t device_number,uint8_t gear);
void can_ack_cb(void (*cb)(uint8_t device_number,uint8_t gear)){
    can_cb=cb;
}

void My_Can_Init(void){
    twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT(CAN_TX_GPIO,CAN_RX_GPIO,
                              TWAI_MODE_NORMAL);
    twai_timing_config_t t  = TWAI_TIMING_CONFIG_500KBITS();
    twai_filter_config_t f  = TWAI_FILTER_CONFIG_ACCEPT_ALL(); 

    esp_err_t ret=twai_driver_install(&g, &t, &f);
    CHECK_ERR(ret,my_can_init_err_cnt,TAG_CAN);
    ret=twai_start();
    CHECK_ERR(ret,my_can_init_err_cnt,TAG_CAN);             
}

esp_err_t My_Can_Transmit(twai_message_t *tx_msg){
    esp_err_t ret=twai_transmit(tx_msg,pdMS_TO_TICKS(10));
    return ret;
}

esp_err_t My_Can_Receive(twai_message_t *rx_msg,uint32_t timeout_ms){
    twai_message_t msg={0};
    esp_err_t ret=twai_receive(&msg,pdMS_TO_TICKS(timeout_ms));
    if(ret!=ESP_OK){
        return ret;             // timeout is normal here, let caller decide whether to log
    }
    *rx_msg=msg;
    return ESP_OK;
}

esp_err_t can_send_device(uint32_t can_id,uint8_t device_number,uint8_t gear){
    twai_message_t tx_msg={
        .identifier=can_id,
        .data_length_code=2,
        .data={device_number,gear},
    };
    esp_err_t ret=My_Can_Transmit(&tx_msg);
    if(ret!=ESP_OK){
        ESP_LOGW(TAG_CAN,"send id 0x%03"PRIx32" failed :%s",can_id,esp_err_to_name(ret));
    }
    return ret;
}

esp_err_t can_receive_ack(twai_message_t *msg,uint32_t timeout_ms){
    esp_err_t ret=My_Can_Receive(msg,timeout_ms);
    if(ret == ESP_ERR_TIMEOUT){
        return ret;
    }
    if(ret!=ESP_OK){
        ESP_LOGD(TAG_CAN,"receive failed :%s",esp_err_to_name(ret));
        return ret;
    }
    for(int i=0;i<DEVICE_NUMBER;i++){
        if(msg->identifier==ack_info[i].ack_id&&msg->data_length_code==3&&(!msg->rtr)){
            if(msg->data[0]==ack_info[i].ack&&msg->data[1]==ack_info[i].device_number){
                if(can_cb){
                can_cb(ack_info[i].device_number,msg->data[2]);
                ESP_LOGI(TAG_CAN,"device:%s number:%d gear:%d receive ack_id:0x%03"PRIx32" ack:0x%02x",
                     ack_info[i].device_name,ack_info[i].device_number,msg->data[2],msg->identifier,
                     ack_info[i].ack);
                return ESP_OK;
                }
                else{
                    ESP_LOGD(TAG_CAN,"callback function is not registered");
                    return ESP_FAIL;
                }
            } 
        }
    }
    return ESP_FAIL;
}

void my_can_poll(void){
    /* 
       When the counter of error exceeds the threshold, the bus-off is triggered. 
       The bus need to be recovered(not automatic recovered rather than manual recovered).
    */
    static bool recovering=false;
    twai_status_info_t st;

    if(twai_get_status_info(&st)!=ESP_OK){
        return; // no driver installed
    }

    switch(st.state){
        case TWAI_STATE_BUS_OFF:
            if(!recovering){
                ESP_LOGE(TAG_CAN,"bus-off! TEC=%"PRIu32" REC=%"PRIu32
                         " tx_failed=%"PRIu32,st.tx_error_counter,
                         st.rx_error_counter,st.tx_failed_count);
                // attention: twai_initiate_recovery() is called and it has a condition
                // condition: state==TWAI_STATE_BUS_OFF
                if(twai_initiate_recovery()==ESP_OK){
                    recovering=true;
                }
            }
            break;
        case TWAI_STATE_RECOVERING:
            break;
        case TWAI_STATE_STOPPED:
            //state is changed from TWAI_STATE_BUS_OFF to TWAI_STATE_STOPPED
            //then call twai_start() to restart the driver
            if(recovering){
                if(twai_start()==ESP_OK){
                    recovering=false;
                    ESP_LOGI(TAG_CAN,"bus recovered driver restarted");
                }
            }
            break;
        default:
            recovering=false;
            break;

    }

}