// NOTE4C PCB 1.0 only. SSD2683 full refresh protocol per color reference 8907e59.
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "panel.h"
#include <string.h>

enum { PWR=6, BUSY=8, RESET=9, DC=10, CS=11, SCK=12, MOSI=13, HOLD=17 };
static const char *TAG="NOTE4C";
static spi_device_handle_t panel;
static DMA_ATTR uint8_t row[100];

static void pause_ms(unsigned ms){vTaskDelay(pdMS_TO_TICKS(ms)+1);}
static esp_err_t ready(const char *step,bool require_low){
    int64_t t=esp_timer_get_time();
    bool seen=false;
    for(;;){
        int64_t ms=(esp_timer_get_time()-t)/1000;
        if(!gpio_get_level(BUSY))seen=true;
        else if((seen || !require_low) && ms>=10){
            ESP_LOGI(TAG,"%s BUSY released after %u ms (low observed=%d)",step,(unsigned)ms,seen);
            return ESP_OK;
        }
        if(ms>=120000 || (require_low && !seen && ms>=1000)){
            ESP_LOGE(TAG,"%s BUSY timeout, low observed=%d",step,seen);
            return ESP_ERR_TIMEOUT;
        }
        pause_ms(5);
    }
}
static esp_err_t send_spi(bool data,uint8_t byte,bool line){
    spi_transaction_t tx={.length=line?800:8};
    if(line)tx.tx_buffer=row;
    else {tx.flags=SPI_TRANS_USE_TXDATA;tx.tx_data[0]=byte;}
    ESP_RETURN_ON_ERROR(gpio_set_level(DC,data),TAG,"DC");
    return spi_device_polling_transmit(panel,&tx);
}
static esp_err_t command(uint8_t cmd,int value){
    ESP_RETURN_ON_ERROR(send_spi(false,cmd,false),TAG,"command %02x",cmd);
    return value<0?ESP_OK:send_spi(true,(uint8_t)value,false);
}
static esp_err_t send_frame(const uint8_t *start){
    ESP_RETURN_ON_ERROR(gpio_set_level(PWR,1),TAG,"EPD power");
    pause_ms(10);
    ESP_RETURN_ON_ERROR(gpio_set_level(RESET,1),TAG,"reset");
    pause_ms(10);
    ESP_RETURN_ON_ERROR(gpio_set_level(RESET,0),TAG,"reset");
    pause_ms(20);
    ESP_RETURN_ON_ERROR(gpio_set_level(RESET,1),TAG,"reset");
    pause_ms(10);
    ESP_RETURN_ON_ERROR(ready("reset",false),TAG,"init");
    ESP_RETURN_ON_ERROR(command(0xe9,1),TAG,"OTP");
    ESP_RETURN_ON_ERROR(command(0x10,-1),TAG,"DTM1");
    ESP_RETURN_ON_ERROR(ready("DTM1",false),TAG,"RAM");
    for(unsigned y=0;y<300;y++){
        memcpy(row,start+y*sizeof row,sizeof row);
        ESP_RETURN_ON_ERROR(send_spi(true,0,true),TAG,"row %u",y);
        if(y%16==15)vTaskDelay(1);
    }
    ESP_LOGI(TAG,"SPI completed: 30000 bytes");
    ESP_RETURN_ON_ERROR(command(4,-1),TAG,"power on");
    ESP_RETURN_ON_ERROR(ready("power on",false),TAG,"power");
    ESP_RETURN_ON_ERROR(command(0x12,0),TAG,"refresh");
    ESP_RETURN_ON_ERROR(ready("refresh",true),TAG,"refresh failed");
    ESP_RETURN_ON_ERROR(command(2,0),TAG,"power off");
    ESP_RETURN_ON_ERROR(ready("power off",false),TAG,"power");
    pause_ms(20);
    return command(7,0xa5);
}
esp_err_t panel_init(void){
    ESP_RETURN_ON_ERROR(gpio_set_level(HOLD,1),TAG,"hold level");
    ESP_RETURN_ON_ERROR(gpio_set_direction(HOLD,GPIO_MODE_OUTPUT),TAG,"hold");
    ESP_RETURN_ON_ERROR(gpio_hold_dis(HOLD),TAG,"release pad");
    // NOTE4C status LED is active low. Keep it dark on battery, including deep sleep.
    ESP_RETURN_ON_ERROR(gpio_set_level(GPIO_NUM_3,1),TAG,"LED off");
    ESP_RETURN_ON_ERROR(gpio_set_direction(GPIO_NUM_3,GPIO_MODE_OUTPUT),TAG,"LED output");
    ESP_RETURN_ON_ERROR(gpio_hold_dis(GPIO_NUM_3),TAG,"release LED pad");
    ESP_RETURN_ON_ERROR(gpio_hold_en(GPIO_NUM_3),TAG,"hold LED off");
    const gpio_config_t out={.pin_bit_mask=(1ULL<<PWR)|(1ULL<<DC)|(1ULL<<RESET),.mode=GPIO_MODE_OUTPUT};
    ESP_RETURN_ON_ERROR(gpio_config(&out),TAG,"outputs");
    ESP_RETURN_ON_ERROR(gpio_set_level(PWR,0),TAG,"EPD power off");
    ESP_RETURN_ON_ERROR(gpio_hold_dis(PWR),TAG,"release power pad");
    const gpio_config_t in={.pin_bit_mask=1ULL<<BUSY,.mode=GPIO_MODE_INPUT};
    ESP_RETURN_ON_ERROR(gpio_config(&in),TAG,"BUSY input");
    spi_bus_config_t bus={.mosi_io_num=MOSI,.miso_io_num=-1,.sclk_io_num=SCK,
        .quadwp_io_num=-1,.quadhd_io_num=-1,.max_transfer_sz=100};
    spi_device_interface_config_t dev={.clock_speed_hz=10000000,.mode=0,.spics_io_num=CS,.queue_size=1};
    ESP_RETURN_ON_ERROR(spi_bus_initialize(SPI3_HOST,&bus,SPI_DMA_CH_AUTO),TAG,"SPI bus");
    ESP_RETURN_ON_ERROR(spi_bus_add_device(SPI3_HOST,&dev,&panel),TAG,"SPI device");
    ESP_RETURN_ON_ERROR(gpio_set_level(HOLD,1),TAG,"power hold");
    return gpio_hold_en(HOLD);
}
esp_err_t panel_draw(const uint8_t *frame){
    esp_err_t result=send_frame(frame);
    ESP_RETURN_ON_ERROR(gpio_set_level(PWR,0),TAG,"EPD rail");
    return result;
}
#ifdef N4C_DASHBOARD
#include "menu_lut.h"
static esp_err_t reg_bytes(uint8_t reg,const uint8_t *s,size_t n){
    ESP_RETURN_ON_ERROR(command(reg,-1),TAG,"cmd");
    for(size_t i=0;i<n;i++)ESP_RETURN_ON_ERROR(send_spi(true,s[i],false),TAG,"data");
    return ESP_OK;
}
#define REG(c,...) do {const uint8_t v[]={__VA_ARGS__}; ESP_RETURN_ON_ERROR(reg_bytes(c,v,sizeof v),TAG,"init");}while(0)
// Community SSD2683 fast black/yellow sequence. No OTP programming.
static esp_err_t send_fast(const uint8_t *frame){
    int64_t start=esp_timer_get_time();
    ESP_RETURN_ON_ERROR(gpio_set_level(PWR,1),TAG,"rail");
    pause_ms(10);
    gpio_set_level(RESET,1);pause_ms(10);
    gpio_set_level(RESET,0);pause_ms(20);
    gpio_set_level(RESET,1);pause_ms(100);
    ESP_RETURN_ON_ERROR(ready("init",false),TAG,"init");
    REG(0,0x2f,0xa9);
    REG(1,7,lut[0],lut[1],lut[2],lut[3],lut[4]);
    REG(0x30,lut[6]);REG(0x82,lut[5]);
    REG(6,0x0f,0x8b,0x9c,0xa5);REG(0xe7,0xa5);REG(0x50,0x97);
    REG(0x61,1,0x90,1,0x2c);REG(0x62,0x62,0x51);REG(0x65,0,0,0,0);REG(0xe9,1);
    ESP_RETURN_ON_ERROR(reg_bytes(0x20,lut,sizeof lut),TAG,"wave");
    ESP_RETURN_ON_ERROR(command(0x10,-1),TAG,"data");
    ESP_RETURN_ON_ERROR(ready("ram",false),TAG,"ram");
    for(int y=0;y<300;y++){
        memcpy(row,frame+100*y,100);
        ESP_RETURN_ON_ERROR(send_spi(true,0,true),TAG,"row");
        if(y%16==15)vTaskDelay(1);
    }
    ESP_LOGI(TAG,"Fast frame prepared and sent in %lld us",(long long)(esp_timer_get_time()-start));
    ESP_RETURN_ON_ERROR(command(4,-1),TAG,"power");
    pause_ms(10);
    ESP_RETURN_ON_ERROR(ready("power",false),TAG,"power");
    ESP_RETURN_ON_ERROR(command(0x12,0),TAG,"refresh");
    ESP_RETURN_ON_ERROR(ready("fast",true),TAG,"BUSY");
    ESP_RETURN_ON_ERROR(command(2,0),TAG,"off");
    ESP_RETURN_ON_ERROR(ready("off",false),TAG,"off");
    pause_ms(20);
    return command(7,0xa5);
}
esp_err_t panel_partial(const uint8_t *transitions){
    esp_err_t result=send_fast(transitions);
    ESP_RETURN_ON_ERROR(gpio_set_level(PWR,0),TAG,"EPD rail");
    return result;
}
#endif
