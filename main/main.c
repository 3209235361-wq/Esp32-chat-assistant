#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "sdkconfig.h"
#include "esp_psram.h"
#include "audio.h"
#include "wifi.h"
#include "ssd1306.h"
#include "key.h"
#include "led.h"
#include "Monitor.h"
#include "device_manager.h"
#include "voice_client.h"
#include "wakeup.h"
#include "my_can.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "my_check.h"
#include "handle_cmd.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
#include "driver/temperature_sensor.h"

//----- quantifiable --------
static int64_t t2;
static int64_t t3;
static TaskHandle_t task_handle = NULL;
//----- quantifiable --------

// ---- WiFi / server 配置：见 main/Kconfig.projbuild，用 idf.py menuconfig 修改 ----
// 实际值存在 sdkconfig 里，而 sdkconfig 已被 .gitignore 忽略，不会进仓库
#define WIFI_SSID      CONFIG_APP_WIFI_SSID
#define WIFI_PASSWORD  CONFIG_APP_WIFI_PASSWORD

#define SERVER_IP      CONFIG_APP_SERVER_IP   // phone hotspot/手机热点：172.20.10.x，连同一热点后查电脑IP
#define SERVER_PORT    CONFIG_APP_SERVER_PORT

static int16_t *rec_buf[2]={NULL,NULL};   // 录音双缓冲（malloc 到 PSRAM）
static int rec_buf_index=0;   // 录音缓冲索引
struct msg{
    int rec_buf_index;
    int samples;
    //----- quantifiable --------
    int64_t t0;
    int64_t t1;
    //----- quantifiable --------
};
static int16_t *play_buf = NULL;   // 播放缓冲
const char *TAG_PLAY = "play";

static char command[16];

QueueHandle_t audio_queue = NULL;
QueueHandle_t key_queue = NULL;
QueueHandle_t command_queue = NULL;
SemaphoreHandle_t for_command = NULL;
SemaphoreHandle_t buf_free[2]={NULL,NULL};//for mic and play

static Header_t header;
Node_t node_motor={.name="motor",.label="1.Motor state",.state=GEAR_CLOSE_T,.state_index=motor_state,.state_table=motor_str_state,.list={NULL,NULL},.func=motor_adjust,
.can_flag=true,.device_number=0,.can_id=MOTOR_ID};
Node_t node_led={.name="led",.label="2.LED state",.state=GEAR_CLOSE_T,.state_index=led_state,.state_table=led_str_state,.list={NULL,NULL},.func=led_adjust,
.can_flag=true,.device_number=1,.can_id=LED_ID};
Node_t node_volume={.name="volume",.label="3.Adjust volume",.state=VOLUME_DEFAULT_T,.state_index=volume_state,.state_table=volume_str_state,.list={NULL,NULL},.func=volume_adjust,
.can_flag=false};
Node_t node_voice={.name="voice",.label="4.Switch voice",.state=STD_CHINESE_FM_MODEL,.state_index=voice_state,.state_table=voice_str_state,.list={NULL,NULL},.func=voice_adjust,
.can_flag=false};

#define REFRESH_VALUE 0xFF
void wifi_change_to(void);
static void can_ack(uint8_t device_number,uint8_t gear);
static void dump_stack_usage(void);

static twai_message_t rx_msg_buffer={0};

//for wakeup
extern i2s_chan_handle_t rx_handle;
extern esp_afe_sr_data_t *afe_data;
extern const esp_afe_sr_iface_t *afe_handle;
static int afe_mic_read(int16_t *rec_buf,int samples){
    size_t rec_len=0;   
    esp_err_t err=i2s_channel_read(rx_handle,rec_buf,samples*2,&rec_len,portMAX_DELAY);
    return (err==ESP_OK)?(int)rec_len:-1;//返回字节数
}

static void Task_AFE_Mic(void *parameter){
    //wakeword=你好小智
    int feed_chunk=afe_handle->get_feed_chunksize(afe_data);
    int16_t *in_buf=heap_caps_malloc(feed_chunk*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(in_buf == NULL){
        ESP_LOGE(TAG_WAKEUP,"Task_AFE_Mic:in_buf malloc failed,inspect heap memory!");
        while(1) vTaskDelay(pdMS_TO_TICKS(100));
    }
    struct msg msg={0,0,0,0};
    static int silence_frames=0;
    bool woken=false;
    int offset=0;
    while(1){
        vTaskDelay(pdMS_TO_TICKS(10));
        
        //读取麦克风数据,feed给afe_data
        if(afe_mic_read(in_buf,feed_chunk)!=feed_chunk*2){
            continue;
        }
        afe_handle->feed(afe_data,in_buf);

        //获取数据
        afe_fetch_result_t *res=afe_handle->fetch(afe_data);

        //唤醒检测
        if(!woken&&res->wakeup_state==WAKENET_DETECTED){

            //----- quantifiable --------
            msg.t0=esp_timer_get_time();
            ESP_LOGI(TAG_WAKEUP,"start time(t0):%lld us",msg.t0);
            //----- quantifiable --------

            xSemaphoreTake(buf_free[rec_buf_index],portMAX_DELAY);
            woken=true;
            silence_frames=0;
            offset=0;
            ESP_LOGI(TAG_WAKEUP,"wake word! index=%d",res->wake_word_index);  
        }

        //录音处理
        if(woken){
            //判断是否超过最大录音缓冲大小
            if(offset+res->data_size>=MAX_SAMPLES*2){
                ESP_LOGI(TAG_WAKEUP,"speech end");
                int samples=offset/2;
                msg.rec_buf_index=rec_buf_index;
                msg.samples=samples;
                rec_buf_index=1-rec_buf_index;

                //----- quantifiable --------
                msg.t1=esp_timer_get_time();
                ESP_LOGI(TAG_WAKEUP,"rec time(t1):%lld us",msg.t1);
                //----- quantifiable --------
                
                xQueueSend(audio_queue, &msg, portMAX_DELAY);
                offset=0;
                silence_frames=0;
                woken=false;                
                vTaskDelay(pdMS_TO_TICKS(100));
                continue;
            }

            //将数据复制到rec_buf
            memcpy((uint8_t *)rec_buf[rec_buf_index]+offset,res->data,res->data_size);    
            offset+=res->data_size;

            //静音检测
            if(res->vad_state==VAD_SILENCE){
                if(++silence_frames>=SILENCE_END_FRAMES){
                    ESP_LOGI(TAG_WAKEUP,"speech end");
                    woken=false;
                    int samples=offset/2;
                    msg.rec_buf_index=rec_buf_index;
                    msg.samples=samples;
                    rec_buf_index=1-rec_buf_index;

                    //----- quantifiable --------
                    msg.t1=esp_timer_get_time();
                    ESP_LOGI(TAG_WAKEUP,"rec time(t1):%lld us",msg.t1);
                    //----- quantifiable --------

                    xQueueSend(audio_queue, &msg, portMAX_DELAY);
                    offset=0;
                    silence_frames=0;
                    vTaskDelay(pdMS_TO_TICKS(100));
                } 
            }
            else{silence_frames=0;}
        }
        
    }
}
static void Task_Handle_Play(void *parameter){
    struct msg msg={0,0,0,0};
    size_t play_len=0; 
    while(1){
        if(xQueueReceive(audio_queue, &msg, portMAX_DELAY)==pdTRUE){
            // if recorded samples is less than 1s, drop it
            if(msg.samples <= 16000){
                ESP_LOGI(TAG_PLAY,"recorded %d samples (<1s) , dropped , try again",msg.samples);
                xSemaphoreGive(buf_free[msg.rec_buf_index]);
                continue;
            }
            play_len= RECV_MAX;
            Voice_Err voice_err=voice_send_receive(rec_buf[msg.rec_buf_index], msg.samples, play_buf, &play_len);

            //----- quantifiable --------
            t2=esp_timer_get_time();
            ESP_LOGI(TAG_PLAY,"net time(t2):%lld us",t2);
            //----- quantifiable --------

            if(voice_err!=VOICE_OK||play_len==0){
                ESP_LOGE(TAG_PLAY,"voice_send_receive failed! Error = %s",voice_err_to_str(voice_err));
                xSemaphoreGive(buf_free[msg.rec_buf_index]);
                continue;
            }
            xSemaphoreGive(buf_free[msg.rec_buf_index]);
            //播放回复
            amp_enable(true);
    
            //----- quantifiable --------
            t3=esp_timer_get_time();
            ESP_LOGI(TAG_PLAY,"startup(amp_gpio reverse) time(t3):%lld us",t3);
            int64_t rec=msg.t1-msg.t0;
            int64_t net=t2-msg.t1;
            int64_t startup=t3-t2;
            int64_t total=t3-msg.t0;
            ESP_LOGI(TAG_PLAY
                ,"total time:%lld us,rec time:%lld us,net time:%lld us,startup(amp_gpio reverse) time:%lld us"
                ,total,rec,net,startup);

            ESP_LOGI(TAG_PLAY,"unused stack: play=%u bytes mic=%u bytes",(unsigned)uxTaskGetStackHighWaterMark(NULL),
                    (unsigned)uxTaskGetStackHighWaterMark(task_handle));
            //----- quantifiable --------

            //播放容量改为最大，确保播放完整（ai回复大小一般会大于录音大小）
            spk_write(play_buf, play_len);
            vTaskDelay(pdMS_TO_TICKS(300));
            amp_enable(false);
            vTaskDelay(pdMS_TO_TICKS(100));
            
            strncpy(command,voice_last_command(),sizeof(command)-1);
            command[sizeof(command)-1]='\0';            
            xQueueSend(command_queue, command , portMAX_DELAY);
        }
        
    }
}

static void Task_Command(void *parameter){
    static char temp_command[16];
    while(1){
        if(xQueueReceive(command_queue, temp_command, portMAX_DELAY)==pdTRUE){
            xSemaphoreTake(for_command,portMAX_DELAY);
            bool found=false;
            found=handle_cmd(temp_command);
            if(found == true){
                ESP_LOGI("Task_Command","Match command:%s",temp_command);
            }
            xSemaphoreGive(for_command);
            int r=REFRESH_VALUE;
            xQueueSend(key_queue, &r, portMAX_DELAY);
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

static void Task_Key(void *parameter){
    static const int pin[4]={KEY_PIN_UP,KEY_PIN_DOWN,KEY_PIN_VERITY,KEY_PIN_EXIT};
    static const int value[4]={UP,DOWN,VERITY,EXIT};
    int last[4];
    for(int i=0;i<4;i++) last[i]=gpio_get_level(pin[i]);
    while(1){
        for(int i=0;i<4;i++){
            int cur=gpio_get_level(pin[i]);
            if(cur == last[i]){continue;}
            vTaskDelay(pdMS_TO_TICKS(KEY_DEBOUNCE_MS));
            if(gpio_get_level(pin[i])!=cur){continue;}
            last[i]=cur;
            if(cur == PIN_LOW){
                xQueueSend(key_queue, &value[i], portMAX_DELAY);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

static void Task_OLED_Display(void *parameter){
    uint32_t key_state=UP;
    mList_t *original_list=header.head.next;
    static int oled_pos=OLED_OUTSIDE;
    show_outside(&header,original_list);
    ssd1306_update();
    while(1){
        BaseType_t got=xQueueReceive(key_queue, &key_state, pdMS_TO_TICKS(100));

        // check pending timeout even when no key/refresh event arrives
        xSemaphoreTake(for_command,portMAX_DELAY);
        for(mList_t *p=header.head.next;p != &header.head;p=p->next){
            Node_t *node=container_of(p,Node_t,list);
            if(node->pending_valid && (int)(xTaskGetTickCount()-node->pending_deadline)>=0){
                node->pending_valid=false;
                ESP_LOGW("can","device %d no ack in time",node->device_number);
                 // state stays the last value
            }
        }
        xSemaphoreGive(for_command);

        if(got != pdTRUE){
            continue;
        }

        if(oled_pos == OLED_OUTSIDE){
            switch(key_state){
                case UP:
                    if(original_list != header.head.next){
                        original_list=original_list->prev;
                    }
                    else{
                        original_list=header.head.prev;
                    }
                    break;
                case DOWN:
                    if(original_list != header.head.prev){
                        original_list=original_list->next;
                    }
                    else{
                        original_list=header.head.next;
                    }
                    break;
                case VERITY:
                    oled_pos=OLED_INSIDE;
                    break;   
                default:
                    show_outside(&header,original_list);
                    ssd1306_update();
                    break;          
                }
            }
        else if(oled_pos == OLED_INSIDE){
            Node_t *node=container_of(original_list,Node_t,list);
            switch(key_state){
                case UP:
                    xSemaphoreTake(for_command,portMAX_DELAY);
                    node->func(node,1);
                    xSemaphoreGive(for_command);
                    break;
                case DOWN:
                    xSemaphoreTake(for_command,portMAX_DELAY);
                    node->func(node,-1);
                    xSemaphoreGive(for_command);
                    break;
                case EXIT:
                    oled_pos=OLED_OUTSIDE;
                    break;
                default:
                    show_inside(node);
                    ssd1306_update();
                    break;
            }     
        }
        if(oled_pos == OLED_OUTSIDE){
            show_outside(&header,original_list);
        }
        else{
            Node_t *node=container_of(original_list,Node_t,list);
            show_inside(node);
        }
        ssd1306_update();
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

static void Can_Receive_Task(void *parameter){
    
    while(1){
        can_receive_ack(&rx_msg_buffer,100);
        my_can_poll();
    }
}

void app_main(void)
{
    for_command=xSemaphoreCreateMutex();
    if(for_command == NULL){
        printf("[Init] xSemaphoreCreateMutex failed!\n");
        while (1) vTaskDelay(pdMS_TO_TICKS(1000));
    }
    buf_free[0]=xSemaphoreCreateBinary();//default 0(can not be used)
    buf_free[1]=xSemaphoreCreateBinary();//default 0(can not be used)
    if(buf_free[0] == NULL || buf_free[1] == NULL){
        printf("[Init] xSemaphoreCreateBinary failed!\n");
        while (1) vTaskDelay(pdMS_TO_TICKS(1000));
    }
    xSemaphoreGive(buf_free[0]);//0->1(can be used)
    xSemaphoreGive(buf_free[1]);//0->1(can be used)
    
    // ---- 1. 外设 初始化 ----
    ssd1306_init(I2C_SDA_PIN, I2C_SCL_PIN);INIT_CHECK_ERR(oled_init_err_cnt,"OLED");
    ssd1306_fill(0);
    ssd1306_update();

    KEY_Init();INIT_CHECK_ERR(key_init_err_cnt,"KEY");
    WakeEngine_Init();INIT_CHECK_ERR(wakeup_init_err_cnt,"WAKEUP");
    
    // register can callback function for refreshing the ssd1306 display
    can_ack_cb(can_ack);
    My_Can_Init();INIT_CHECK_ERR(my_can_init_err_cnt,"MY_CAN");
    
    list_init(&header);
    list_insert_tail(&header,&node_motor);
    list_insert_tail(&header,&node_led);
    list_insert_tail(&header,&node_volume);
    list_insert_tail(&header,&node_voice);
    if(list_isEmpty(&header)){
        printf("[Init] List is empty!\n");
        while(1) vTaskDelay(pdMS_TO_TICKS(1000));
    }

    // ---- 2. 先拉起 UI 任务 ----
    //不依赖wifi
    key_queue=xQueueCreate(8, sizeof(int));
    xTaskCreate(Task_OLED_Display, "OLED", 3072, NULL, 1, NULL);
    xTaskCreate(Task_Key, "Key", 2048, NULL, 2, NULL);

    // ---- 3. 音频初始化 ----
    Audio_Init();INIT_CHECK_ERR(audio_init_err_cnt,"AUDIO");
    amp_enable(false);  // 先静音

    // ---- 4. 连接 WiFi ----
    // 注意：WiFi_Connect 内部是 portMAX_DELAY 阻塞等 IP，连不上会一直卡在这句。
    WiFi_SetStateCallBack(wifi_change_to);
    printf("[Init] WiFi connecting...\n");
    WiFi_Connect(WIFI_SSID, WIFI_PASSWORD);
    printf("[Init] WiFi OK\n");

    // ---- 5. 设后端地址 + 分配缓冲区 ----
    voice_set_server(SERVER_IP, SERVER_PORT);
    rec_buf[0] = heap_caps_malloc(MAX_SAMPLES * sizeof(int16_t),MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    rec_buf[1] = heap_caps_malloc(MAX_SAMPLES * sizeof(int16_t),MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    play_buf = heap_caps_malloc(RECV_MAX   * sizeof(int16_t),MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!rec_buf[0] || !rec_buf[1] || !play_buf) {
        printf("[Init] malloc failed! rec[0]=%p rec[1]=%p  play=%p\n", rec_buf[0], rec_buf[1], play_buf);
        while (1) vTaskDelay(pdMS_TO_TICKS(1000));
    }

    size_t external_min_size = heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM);
    printf("[Init] external_min_size=%u bytes (lowest since boot)\n", (unsigned)external_min_size);
    size_t ps_cur_size = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    printf("[Init] psram_current_size=%u bytes\n", (unsigned)ps_cur_size);

    size_t internal_mini_size = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    printf("[Init] internal_min_size=%u bytes (lowest since boot)\n", (unsigned)internal_mini_size);
    size_t s_cur_size =  heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    printf("[Init] heap_current_size=%u bytes\n", (unsigned)s_cur_size);

    printf("[Init] rec=%zu samples  play=%zu samples  free_size=%u bytes\n", MAX_SAMPLES, RECV_MAX, (unsigned)s_cur_size);

    audio_queue=xQueueCreate(1, sizeof(struct msg));
    command_queue=xQueueCreate(1, sizeof(command));

    //----- quantifiable --------
    static temperature_sensor_handle_t tsens = NULL;
    static float chip_temp = 0.0f;

    temperature_sensor_config_t ts_cfg = TEMPERATURE_SENSOR_CONFIG_DEFAULT(20, 100);
    temperature_sensor_install(&ts_cfg, &tsens);
    temperature_sensor_enable(tsens);
    //----- quantifiable --------

    xTaskCreate(Task_AFE_Mic, "Mic", 4096, NULL, 3, &task_handle);
    xTaskCreate(Task_Handle_Play, "Play", 8192, NULL, 2, NULL);
    xTaskCreate(Task_Command, "Command", 4096, NULL, 1, NULL);
    xTaskCreate(Can_Receive_Task, "Can_Receive_Task", 4096, NULL, 1, NULL);

    //----- quantifiable --------
    static int64_t last = 0;
    //----- quantifiable --------

    while (1){
        //----- quantifiable --------
        int64_t now=esp_timer_get_time();
        /* trigger every 10 min */
        if(now-last > 600000000){
            dump_stack_usage();
            temperature_sensor_get_celsius(tsens, &chip_temp);
            size_t external_min_size = heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM);
            size_t ps_cur_size = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
            size_t internal_mini_size = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
            size_t s_cur_size =  heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
            ESP_LOGI("MEM", "psram: min=%u | cur=%u heap: min=%u | cur=%u  temperature=%.1fC", 
                     (unsigned)external_min_size, (unsigned)ps_cur_size, (unsigned)internal_mini_size, (unsigned)s_cur_size, chip_temp);   
            last=now;
        }
        //----- quantifiable --------
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

void wifi_change_to(void){
    int r=REFRESH_VALUE;
    xQueueSend(key_queue,&r,0);//不阻塞
}
static void can_ack(uint8_t device_number,uint8_t gear){
    xSemaphoreTake(for_command,portMAX_DELAY);
    Node_t *node=find_dev(&header,device_number);
    if(node&&node->pending_valid&&gear==node->state_index[node->pending_state]){
        node->pending_valid=false;
        node->state=node->pending_state;
    }
    xSemaphoreGive(for_command);
    int r=REFRESH_VALUE;
    xQueueSend(key_queue,&r,0);//不阻塞
}
static void dump_stack_usage(void)
{
    static char buf[2048];   // 放静态区，格式化时不再额外吃任务栈
    vTaskList(buf);
    ESP_LOGI("STACK", "\nTask\t\tState\tPrio\tStack\tNum\tCore\n%s", buf);
}
