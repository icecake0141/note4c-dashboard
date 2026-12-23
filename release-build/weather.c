#include "online.h"
#include "profile.h"
#include "weather.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "nvs_flash.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define TAG "N4Csetup"
static bool pending;
#include "esp_attr.h"
#include "esp_rom_crc.h"
static RTC_DATA_ATTR weather_profile_t saved;
static RTC_DATA_ATTR uint32_t saved_crc;
static RTC_DATA_ATTR int state;
static uint32_t checksum(void) {
    return esp_rom_crc32_le(0,(const uint8_t *)&saved,sizeof saved);
}
static bool configured(void) {
    return valid_profile(&saved) && saved_crc==checksum();
}
int weather_status(void) {return configured()?state:UNSET;}
unsigned market_mask(void) {return configured()?saved.markets:0;}
static bool storage(weather_profile_t *p, enum setup_event event) {
    if (event==SAVE) {
        saved=*p;
        saved_crc=checksum();
        return true;
    }
    if (event==CLEAR) {
        profile_wipe(&saved,sizeof saved);
        saved_crc=0;
        // Clear any earlier v2 entry on explicit request only.
        nvs_handle_t h;
        if(nvs_flash_init()!=ESP_OK)return false;
        esp_err_t e=nvs_open("n4c_weather",NVS_READWRITE,&h);
        if(e!=ESP_OK)return false;
        e=nvs_erase_key(h,"v2");
        if(e==ESP_ERR_NVS_NOT_FOUND)e=ESP_OK;
        if(e==ESP_OK)e=nvs_commit(h);
        nvs_close(h);
        return e==ESP_OK;
    }
    if(!configured())return false;
    *p=saved;
    return true;
}

bool online_pending(void) { return pending; }
bool online_usb(uint8_t c) {
    static setup_rx_t rx;
    static int64_t last;
    int64_t now=esp_timer_get_time();
    if (rx.active && now-last>3000000) profile_wipe(&rx,sizeof rx);
    last=now;
    weather_profile_t p={0};
    enum setup_event event=profile_byte(&rx,c,&p);
    if (event==QUERY) ESP_LOGI(TAG,"NOTE4C weather v3");
    if (event==SAVE || event==CLEAR || event==INVALID) {
        bool ok=event!=INVALID && storage(&p,event);
        profile_wipe(&p,sizeof p);
        if (ok || event==CLEAR) pending=true;
        ESP_LOGI(TAG,"%s",!ok?"rejected":event==CLEAR?"cleared":"saved");
    }
    return event!=OTHER;
}

static bool fetch(feeds_t *f,int day,const weather_profile_t *p,int k) {
    char url[384];
    int n=snprintf(url,sizeof url,
        "https://api.open-meteo.com/v1/forecast?latitude=%.2f&longitude=%.2f"
        "&daily=weather_code,temperature_2m_min,temperature_2m_max,precipitation_probability_max,sunrise,sunset"
        "&hourly=precipitation_probability,temperature_2m&timezone=Asia%%2FTokyo&forecast_days=2",
        p->lat/100.0,p->lon/100.0);
    static const char *assets[SOURCES]={NULL,
        "https://www.am.mufg.jp/fund_file/setteirai/253425.csv",
        "https://www.pictet.co.jp/content/pamweb/jp/ja/fund/goldh/jcr:content/root/container/container_2102358724/container_149085686/chart.model.json",
        "https://data-api.ecb.europa.eu/service/data/EXR/D.USD+JPY.EUR.SP00.A?lastNObservations=160&format=csvdata"};
    if (n<0 || n>=(int)sizeof url) return false;
    esp_http_client_config_t cfg={.url=k?assets[k]:url,.crt_bundle_attach=esp_crt_bundle_attach,
        .timeout_ms=8500,.disable_auto_redirect=true,.buffer_size=2048,.buffer_size_tx=1024};
    parser_t *parser=calloc(1,sizeof *parser);
    if (!parser) return false;
    parser->kind=k;
    esp_http_client_handle_t h=esp_http_client_init(&cfg);
    bool ok=false;
    if (h) {
        esp_http_client_set_header(h,"Accept-Encoding","identity");
        if (esp_http_client_open(h,0)==ESP_OK && esp_http_client_fetch_headers(h)>=0 &&
            esp_http_client_get_status_code(h)==200) {
            int total=0;
            int64_t until=esp_timer_get_time()+20000000;
            char buf[512];
            while (!parser->failed && esp_timer_get_time()<until) {
                int got=esp_http_client_read(h,buf,sizeof buf);
                if (got<=0) break;
                if ((total+=got)>524288) {parser->failed=true; break;}
                feed_chunk(parser,buf,got);
                if (esp_http_client_is_complete_data_received(h)) break;
            }
            ok=esp_http_client_is_complete_data_received(h) && feed_finish(parser,f,day);
        }
        esp_http_client_cleanup(h);
    }
    free(parser);
    return ok;
}

static void notice(void *arg,esp_event_base_t base,int32_t id,void *data) {
    xEventGroupSetBits((EventGroupHandle_t)arg,base==IP_EVENT?1:2);
}
static int clock_day(int *hour) {
    time_t t=time(NULL);
    if (t<1767225600LL || t>=4102444800LL) return 0;
    t+=32400;
    *hour=t/3600%24;
    return t/86400;
}
static int refresh(feeds_t *f,weather_profile_t *p,unsigned mask) {
    static esp_netif_t *sta;
    esp_log_level_set("wifi",ESP_LOG_ERROR);
    esp_log_level_set("esp_netif_handlers",ESP_LOG_ERROR);
    esp_log_level_set("HTTP_CLIENT",ESP_LOG_NONE);
    if (!sta) {
        if (esp_netif_init()!=ESP_OK || esp_event_loop_create_default()!=ESP_OK) return WIFI_ERROR;
        sta=esp_netif_create_default_wifi_sta();
        if (!sta) return WIFI_ERROR;
    }
    wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();
    init.nvs_enable=0;
    if (esp_wifi_init(&init)!=ESP_OK) return WIFI_ERROR;
    wifi_config_t cfg={0};
    memcpy(cfg.sta.ssid,p->ssid,32);
    memcpy(cfg.sta.password,p->password,64);
    cfg.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;
    cfg.sta.sae_pwe_h2e=WPA3_SAE_PWE_BOTH;
    EventGroupHandle_t ev=xEventGroupCreate();
    esp_event_handler_instance_t ip=NULL,disc=NULL;
    int result=WIFI_ERROR;
    if (!ev || esp_event_handler_instance_register(IP_EVENT,IP_EVENT_STA_GOT_IP,notice,ev,&ip)!=ESP_OK ||
        esp_event_handler_instance_register(WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,notice,ev,&disc)!=ESP_OK ||
        esp_wifi_set_storage(WIFI_STORAGE_RAM)!=ESP_OK || esp_wifi_set_mode(WIFI_MODE_STA)!=ESP_OK ||
        esp_wifi_set_config(WIFI_IF_STA,&cfg)!=ESP_OK || esp_wifi_start()!=ESP_OK ||
        esp_wifi_connect()!=ESP_OK || !(xEventGroupWaitBits(ev,3,pdTRUE,pdFALSE,pdMS_TO_TICKS(12000))&1))
        goto done;
    ESP_LOGI(TAG,"connected");
    esp_sntp_config_t ntp=ESP_NETIF_SNTP_DEFAULT_CONFIG("ntp.nict.jp");
    if (esp_netif_sntp_init(&ntp)==ESP_OK) {
        esp_netif_sntp_sync_wait(pdMS_TO_TICKS(6000));
        esp_netif_sntp_deinit();
    }
    int hour=0,day=clock_day(&hour);
    result=CLOCK_ERROR;
    if (day) {
        mask|=due_sources(f,day,hour)&(1u|p->markets);
        mark_attempt(f,day,hour,mask);
        result=state;
        if(mask&1)result=fetch(f,day,p,0)?CURRENT:FETCH_ERROR;
        ESP_LOGI(TAG,"%s",result==CURRENT?"weather ok":"weather failed");
        for(int k=1;k<SOURCES;k++)if(mask&(1u<<k)){
            bool ok=fetch(f,day,p,k);
            ESP_LOGI(TAG,"market %d %s",k,ok?"ok":"failed");
        }
    }
done:
    profile_wipe(&cfg,sizeof cfg);
    esp_wifi_stop();
    if (ip) esp_event_handler_instance_unregister(IP_EVENT,IP_EVENT_STA_GOT_IP,ip);
    if (disc) esp_event_handler_instance_unregister(WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,disc);
    if (ev) vEventGroupDelete(ev);
    esp_wifi_deinit();
    return result;
}

unsigned online_update(feeds_t *f,bool cold) {
    int hour=0,day=clock_day(&hour);
    bool reset=pending || cold;
    if(reset)memset(f,0,sizeof *f);
    pending=false;
    weather_profile_t profile={0};
    if(!storage(&profile,OTHER)){
        memset(f,0,sizeof *f);
        state=UNSET;
        return 0;
    }
    unsigned mask=(reset || !day ? 15u : due_sources(f,day,hour)) & (1u|profile.markets);
    if(!mask){profile_wipe(&profile,sizeof profile);return 0;}
    if(day)mark_attempt(f,day,hour,mask);
    int result=refresh(f,&profile,mask);
    profile_wipe(&profile,sizeof profile);
    if(mask&1 || result==CURRENT || result==FETCH_ERROR)state=result;
    if(result==WIFI_ERROR)ESP_LOGI(TAG,"wifi failed");
    if(result==CLOCK_ERROR)ESP_LOGI(TAG,"time failed");
    ESP_LOGI(TAG,"finished");
    return f->valid & mask;
}
