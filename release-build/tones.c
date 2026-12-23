// Short sine bursts. No sampled audio or files on the device.
#include "cues.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/i2s_std.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include <math.h>

enum { POWER=42, AMP=46, STOP=3 };
static QueueHandle_t events;
static SemaphoreHandle_t finished;
static esp_codec_dev_handle_t codec;

static bool open_output(void){
    i2c_master_bus_handle_t bus;
    i2c_master_bus_config_t i2c={.i2c_port=I2C_NUM_0,.sda_io_num=47,.scl_io_num=48,
        .clk_source=I2C_CLK_SRC_DEFAULT,.glitch_ignore_cnt=7,.flags.enable_internal_pullup=true};
    if(i2c_new_master_bus(&i2c,&bus)!=ESP_OK ||
       i2c_master_probe(bus,ES8311_CODEC_DEFAULT_ADDR>>1,100)!=ESP_OK)return false;
    i2s_chan_handle_t tx;
    i2s_chan_config_t ch=I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0,I2S_ROLE_MASTER);
    ch.auto_clear=true;
    i2s_std_config_t fmt={
        .clk_cfg=I2S_STD_CLK_DEFAULT_CONFIG(16000),
        .slot_cfg=I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,I2S_SLOT_MODE_STEREO),
        .gpio_cfg={.mclk=14,.bclk=15,.ws=38,.dout=45,.din=I2S_GPIO_UNUSED}};
    if(i2s_new_channel(&ch,&tx,NULL)!=ESP_OK || i2s_channel_init_std_mode(tx,&fmt)!=ESP_OK ||
       i2s_channel_enable(tx)!=ESP_OK)return false;
    audio_codec_i2s_cfg_t data={.port=I2S_NUM_0,.tx_handle=tx};
    audio_codec_i2c_cfg_t ctl={.port=I2C_NUM_0,.addr=ES8311_CODEC_DEFAULT_ADDR,.bus_handle=bus};
    es8311_codec_cfg_t es={.ctrl_if=audio_codec_new_i2c_ctrl(&ctl),.gpio_if=audio_codec_new_gpio(),
        .codec_mode=ESP_CODEC_DEV_WORK_MODE_DAC,.pa_pin=-1,.use_mclk=true,
        .hw_gain={.pa_voltage=5.0f,.codec_dac_voltage=3.3f}};
    if(!es.ctrl_if || !es.gpio_if)return false;
    esp_codec_dev_cfg_t dev={.dev_type=ESP_CODEC_DEV_TYPE_OUT,
        .data_if=audio_codec_new_i2s_data(&data),.codec_if=es8311_codec_new(&es)};
    if(!dev.data_if || !dev.codec_if || !(codec=esp_codec_dev_new(&dev)))return false;
    esp_codec_dev_sample_info_t fs={.bits_per_sample=16,.channel=1,.sample_rate=16000};
    return esp_codec_dev_open(codec,&fs)==0 && esp_codec_dev_set_out_vol(codec,65)==0;
}
static void worker(void *arg){
    gpio_set_level(POWER,1);
    vTaskDelay(pdMS_TO_TICKS(50));
    int code;
    if(open_output()){
        while(xQueueReceive(events,&code,portMAX_DELAY) && code!=STOP){
            static int16_t pcm[2560];
            const int hz=code==MOVE?660:code==APPLY?880:520;
            for(int i=0;i<800;i++){
                float fade=sinf(3.141593f*i/800);
                pcm[960+i]=(int16_t)(9500*fade*fade*sinf(6.283185f*hz*i/16000));
            }
            gpio_set_level(AMP,1);
            int result=esp_codec_dev_write(codec,pcm,sizeof pcm);
            vTaskDelay(pdMS_TO_TICKS(170));
            gpio_set_level(AMP,0);
            if(result!=0)break;
        }
        esp_codec_dev_close(codec);
    }
    gpio_set_level(POWER,0);
    xSemaphoreGive(finished);
    vTaskDelete(NULL);
}
void cues_init(void){
    gpio_config_t cfg={.pin_bit_mask=(1ULL<<POWER)|(1ULL<<AMP),.mode=GPIO_MODE_OUTPUT};
    gpio_config(&cfg);
    gpio_set_level(AMP,0);gpio_set_level(POWER,0);
    gpio_hold_dis(AMP);gpio_hold_dis(POWER);
}
void cue_play(enum cue cue){
    if(!events){
        finished=xSemaphoreCreateBinary();
        events=xQueueCreate(1,sizeof(int));
        if(!finished || !events || xTaskCreate(worker,"n4c-tone",5120,NULL,4,NULL)!=pdPASS){
            if(events)vQueueDelete(events);
            if(finished)vSemaphoreDelete(finished);
            events=NULL;finished=NULL;return;
        }
    }
    int code=cue;
    xQueueOverwrite(events,&code);
}
void cues_stop(void){
    if(events){
        int code=STOP;
        xQueueOverwrite(events,&code);
        xSemaphoreTake(finished,pdMS_TO_TICKS(1000));
    }
    gpio_set_level(AMP,0);gpio_set_level(POWER,0);
    gpio_hold_en(AMP);gpio_hold_en(POWER);
}
