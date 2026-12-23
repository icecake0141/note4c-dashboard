#include "battery.h"
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_log.h"

static power_filter_t filter;
static charge_t status;
static bool pins_ok;

void battery_init(void){
    const gpio_config_t inputs={
        .pin_bit_mask=(1ULL<<GPIO_NUM_1)|(1ULL<<GPIO_NUM_2),
        .mode=GPIO_MODE_INPUT,.pull_up_en=GPIO_PULLUP_DISABLE,.pull_down_en=GPIO_PULLDOWN_DISABLE};
    pins_ok=gpio_config(&inputs)==ESP_OK;
}
void battery_poll(int64_t now){
    if(pins_ok)status=charge_observe(&filter,now,!gpio_get_level(GPIO_NUM_2),gpio_get_level(GPIO_NUM_1));
}
battery_t battery_read(void){
    battery_t result={.percent=-1,.state=status};
    const adc_oneshot_unit_init_cfg_t unit={.unit_id=ADC_UNIT_1};
    const adc_oneshot_chan_cfg_t channel={.atten=ADC_ATTEN_DB_12,.bitwidth=ADC_BITWIDTH_12};
    const adc_cali_curve_fitting_config_t config={
        .unit_id=ADC_UNIT_1,.chan=ADC_CHANNEL_3,.atten=ADC_ATTEN_DB_12,.bitwidth=ADC_BITWIDTH_12};
    adc_oneshot_unit_handle_t adc=NULL;
    adc_cali_handle_t cal=NULL;
    if(adc_oneshot_new_unit(&unit,&adc)!=ESP_OK)return result;
    if(adc_oneshot_config_channel(adc,ADC_CHANNEL_3,&channel)!=ESP_OK ||
       adc_cali_create_scheme_curve_fitting(&config,&cal)!=ESP_OK)goto done;
    int sum=0;
    for(int i=0;i<10;i++){
        int raw,mv;
        if(adc_oneshot_read(adc,ADC_CHANNEL_3,&raw)!=ESP_OK ||
           adc_cali_raw_to_voltage(cal,raw,&mv)!=ESP_OK || mv<1250 || mv>2250)goto done;
        sum+=2*mv;
    }
    result.percent=battery_percent(sum/10);
    ESP_LOGI("N4Cbat","%d mV, estimate %d%%, state %d",sum/10,result.percent,(int)status);
done:
    if(cal)adc_cali_delete_scheme_curve_fitting(cal);
    adc_oneshot_del_unit(adc);
    return result;
}
