#include "device_manager.h"
#include "Monitor.h"
#include "led.h"
#include "audio.h"
#include "my_can.h"
#include "esp_log.h"
#include <assert.h>
#include <stdbool.h>

void list_init(Header_t *header){
    assert(header);
    header->head.next=&header->head;
    header->head.prev=&header->head;
}
void list_insert_tail(Header_t *header,Node_t *node){
    assert(header);
    assert(node);
    header->head.prev->next=&node->list;
    node->list.prev=header->head.prev;
    header->head.prev=&node->list;
    node->list.next=&header->head;
}

bool list_isEmpty(Header_t *header){
    assert(header);
    return (header->head.next == &header->head)?true:false;
}

Node_t *find_dev(Header_t *header,uint8_t device_number){
    assert(header);
    for(mList_t *p=header->head.next;p != &header->head;p=p->next){
        Node_t *node=container_of(p,Node_t,list);
        if(node->can_flag && node->device_number == device_number) return node;
    }
    return NULL;
}

/* set pending before transmit, restore it if transmit fails.
   caller must hold for_command. */
esp_err_t can_send_pending(Node_t *node,int state){
    assert(node);
    assert(node->state_index);
    int old_state=node->pending_state;
    bool old_valid=node->pending_valid;
    TickType_t old_deadline=node->pending_deadline;

    node->pending_state=state;
    node->pending_valid=true;
    node->pending_deadline=xTaskGetTickCount()+pdMS_TO_TICKS(500);//timeout=500ms

    esp_err_t ret=can_send_device(node->can_id,node->device_number,node->state_index[state]);
    if(ret != ESP_OK){
        node->pending_state=old_state;
        node->pending_valid=old_valid;
        node->pending_deadline=old_deadline;
    }
    return ret;
}

/* motor is handled by can(stm32) */
void motor_adjust(struct Node *node,int d){
    assert(node);
    assert(node->can_flag == true);
    int state=node->state;
    state+=d;
    if(state < GEAR_CLOSE_T) state=GEAR_MAX_T;
    if(state > GEAR_MAX_T) state=GEAR_CLOSE_T;
    can_send_pending(node,state);
}
/* led is handled by can(stm32) */
void led_adjust(struct Node *node,int d){
    assert(node);
    assert(node->can_flag == true);
    int state=node->state;
    state+=d;
    if(state < GEAR_CLOSE_T) state=GEAR_MAX_T;
    if(state > GEAR_MAX_T) state=GEAR_CLOSE_T;
    can_send_pending(node,state);
}

/* volume is handled by local mcu(esp32) */
void volume_adjust(struct Node *node,int d){
    assert(node);
    assert(node->can_flag == false);
    int state=node->state;
    state+=d;
    if(state < VOLUME_CLOSE_T) state=VOLUME_MAX_T;
    if(state > VOLUME_MAX_T) state=VOLUME_CLOSE_T;
    node->state=state;
    spk_set_volume(node->state_index[state]);
}
/* voice is handled by local mcu(esp32) */
void voice_adjust(struct Node *node,int d){
    assert(node);
    assert(node->can_flag == false);
    int state=node->state;
    state+=d;
    if(state < STD_CHINESE_FM_MODEL) state=ENGLISH_M_MODEL;
    if(state > ENGLISH_M_MODEL) state=STD_CHINESE_FM_MODEL;
    node->state=state;
    vocal_line_set(state);
}