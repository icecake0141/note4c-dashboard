#include "panel.h"
#include "placement.h"
#include "online.h"
#include "cues.h"
#include "water.h"
#include "nvs_flash.h"
#include "live.h"
#include "terminal.h"
#include "datetime_ui.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_rom_crc.h"
#include "esp_system.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/rtc_io.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include <time.h>
#include <sys/time.h>
#include "hal/usb_serial_jtag_ll.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *TAG="N4C";
extern const uint8_t start[] asm("_binary_cards_bin_start");
extern const uint8_t end[] asm("_binary_cards_bin_end");
static catalog_t catalog;
static N4C_LARGE display_t display;
static terminal_t ui;
static N4C_LARGE uint8_t transitions[FRAME_BYTES];
typedef struct { const uint8_t *data; bool partial; } panel_job_t;
static unsigned partial_count;
static bool was_dashboard,requested_dashboard;
static int shown_day,shown_hour;
static QueueHandle_t jobs,results;
static RTC_DATA_ATTR struct {
    study_t study;
    feeds_t feeds;
    battery_t battery;
    unsigned base,word;
    unsigned partial_count;
    int day,hour;
    uint32_t image_crc;
    unsigned dark;
    uint32_t crc;
} retained;
static uint32_t checksum(void){
    return esp_rom_crc32_le(0,(const uint8_t *)&retained,sizeof(retained)-sizeof(retained.crc));
}
static int64_t millis(void){return esp_timer_get_time()/1000;}
// GPIO3 is active low. Keep the high pad hold until PWM is running.
enum { LED_ON_TICKS=10, LED_FEEDBACK_MS=5000 };
static bool led_running;
static int64_t led_until;
static void dim_led(void){
    led_until=millis()+LED_FEEDBACK_MS;
    if(led_running || !LED_ON_TICKS)return;
    const ledc_timer_config_t timer={
        .speed_mode=LEDC_LOW_SPEED_MODE,.timer_num=LEDC_TIMER_0,
        .duty_resolution=LEDC_TIMER_10_BIT,.freq_hz=2000,.clk_cfg=LEDC_AUTO_CLK};
    const ledc_channel_config_t led={
        .gpio_num=GPIO_NUM_3,.speed_mode=LEDC_LOW_SPEED_MODE,.channel=LEDC_CHANNEL_0,
        .timer_sel=LEDC_TIMER_0,.duty=1024-LED_ON_TICKS};
    if(ledc_timer_config(&timer)==ESP_OK && ledc_channel_config(&led)==ESP_OK){
        led_running=true;
        gpio_hold_dis(GPIO_NUM_3);
    }else ESP_LOGW(TAG,"LED PWM unavailable");
}
static void led_off(void){
    if(!led_running)return;
    ledc_stop(LEDC_LOW_SPEED_MODE,LEDC_CHANNEL_0,1);
    gpio_set_level(GPIO_NUM_3,1);
    gpio_set_direction(GPIO_NUM_3,GPIO_MODE_OUTPUT);
    gpio_hold_en(GPIO_NUM_3);
    led_running=false;
}
static unsigned buttons(void){
    return (!gpio_get_level(0)?KEY_FRONT:0) | (!gpio_get_level(39)?KEY_UP:0) |
           (!gpio_get_level(18)?KEY_DOWN:0);
}
static void worker(void *arg){
    panel_job_t job;
    while(xQueueReceive(jobs,&job,portMAX_DELAY)==pdTRUE){
        esp_err_t result=job.partial?panel_partial(job.data):panel_draw(job.data);
        xQueueSend(results,&result,portMAX_DELAY);
    }
    vTaskDelete(NULL);
}
// UTC seconds from the local USB host. Never substitute a build or sample date.
static bool sync_usb(void){
    static char line[16];
    static size_t n;
    // Direct polling, as in IDF's no-driver VFS. No RX ring buffer is installed.
    uint8_t ch;
    for(int i=0;i<32 && usb_serial_jtag_ll_read_rxfifo(&ch,1)==1;i++){
        if(online_usb(ch)){n=0;continue;}
        if(ch=='T'){n=0;line[n++]=ch;continue;}
        if(n && ch>='0' && ch<='9' && n<11){line[n++]=ch;continue;}
        if(n==11 && (ch=='\r' || ch=='\n')){
            line[n]=0;
            n=0;
            long long sec=atoll(line+1);
            if(sec>=1767225600LL && sec<4102444800LL){
                struct timeval tv={.tv_sec=sec};
                if(settimeofday(&tv,NULL)==0){ESP_LOGI(TAG,"UTC sync OK");return true;}
            }
        }
        n=0;
    }
    return false;
}
static civil_time_t local_now(time_t *epoch,int *rise,int *set){
    *epoch=time(NULL);
    if(*epoch<1767225600LL)return (civil_time_t){0};
    time_t jst=*epoch+32400;
    struct tm tm;
    gmtime_r(&jst,&tm);
    int day=jst/86400;
    *rise=360;*set=1080;
    for(int i=0;i<2 && (retained.feeds.valid&1);i++){
        forecast_t *w=retained.feeds.days+i;
        if(w->day==day){*rise=w->rise;*set=w->set;break;}
    }
    return (civil_time_t){tm.tm_year+1900,tm.tm_mon+1,tm.tm_mday,tm.tm_hour,tm.tm_min};
}
static RTC_DATA_ATTR int water_setting;
typedef struct {
    room_settings_t settings;
    int64_t started;
    unsigned marks,piece,saved;
    bool active,ending;
} water_session_t;
// Only commit once, after I2S playback. Never erase NVS on an error.
static unsigned load_mix(void){
    nvs_handle_t h;
    if(nvs_flash_init()!=ESP_OK || nvs_open("n4c_sound",NVS_READONLY,&h)!=ESP_OK)return ROOM_DEFAULT;
    uint16_t v=0;
    esp_err_t rc=nvs_get_u16(h,"mix",&v);
    nvs_close(h);
    return rc==ESP_OK && room_valid(v)?v:ROOM_DEFAULT;
}
static void store_mix(unsigned value){
    nvs_handle_t h;
    esp_err_t rc=nvs_open("n4c_sound",NVS_READWRITE,&h);
    if(rc==ESP_OK){
        rc=nvs_set_u16(h,"mix",(uint16_t)value);
        if(rc==ESP_OK)rc=nvs_commit(h);
        nvs_close(h);
    }
    if(rc!=ESP_OK)ESP_LOGW(TAG,"Audio settings save: %s",esp_err_to_name(rc));
}
static void start_water_mode(water_session_t *s){
    led_off();
    if(water_setting<1 || water_setting>WATER_MAX)water_setting=WATER_DEFAULT;
    *s=(water_session_t){.started=millis(),.marks=WATER_MINUTES};
    s->saved=s->settings.value=load_mix();
    water_environment(s->saved);
    s->active=water_start(water_setting,&s->piece);
    if(s->active){
        ui.base=HOME;
        restore_view(&ui);
        ESP_LOGI(TAG,"Water start level=%d",water_setting);
    }
}
// Poll alongside the panel worker. Even a full refresh must not block stop/volume.
static bool poll_water(water_session_t *s,unsigned mask,int64_t now){
    enum room_action event=room_scan(&s->settings,mask);
    if(event==ROOM_DRAW)water_environment(s->settings.value);
    if(event==ROOM_LOUDER && water_setting<WATER_MAX)water_volume(++water_setting);
    if(event==ROOM_SOFTER && water_setting>1)water_volume(--water_setting);
    if(event==ROOM_STOP || now-s->started>=WATER_DURATION_MS+500)water_volume(0);
    if(water_active() && now-s->started<WATER_DURATION_MS+2000){
        unsigned marks=water_marks(water_progress());
        if(marks && marks!=s->marks){s->marks=marks;return true;}
        return event==ROOM_DRAW;
    }
    if(s->saved!=s->settings.value)store_mix(s->settings.value);
    s->active=false;
    s->ending=true;
    ESP_LOGI(TAG,"Water finished level=%d elapsed=%lld",water_setting,(long long)(now-s->started));
    ui.keys=(keys_t){0};
    ui.input.held=false;
    ui.input.raw_down=true;
    return true;
}
static void sleep_now(void){
    led_off();
    cues_stop();
    memory_sample("sleep");
    int rise=360,set=1080;
    time_t epoch;
    civil_time_t date=local_now(&epoch,&rise,&set);
    if(date.year){
        int seconds=minutes_to_update(date.hour*60+date.minute,rise,set)*60-epoch%60;
        ESP_ERROR_CHECK(esp_sleep_enable_timer_wakeup((uint64_t)seconds*1000000));
    }else ESP_ERROR_CHECK(esp_sleep_enable_timer_wakeup(6ULL*3600*1000000));
    ESP_ERROR_CHECK(esp_sleep_enable_ext1_wakeup_io((1ULL<<0)|(1ULL<<18),ESP_EXT1_WAKEUP_ANY_LOW));
    retained.study=ui.study;retained.base=ui.base;retained.word=ui.saved_word;
    retained.partial_count=partial_count;
    retained.battery=ui.battery;
    retained.day=shown_day;retained.hour=shown_hour;retained.dark=ui.dark;
    retained.image_crc=esp_rom_crc32_le(0,display.buffers[display.active],FRAME_BYTES);
    retained.crc=checksum();
    ESP_ERROR_CHECK(gpio_hold_en(6));
    gpio_deep_sleep_hold_en();
    ESP_LOGI(TAG,"Sleeping: front clock, down browse");
    fflush(stdout);
    esp_deep_sleep_start();
}

void app_main(void){
    bool waking=esp_reset_reason()==ESP_RST_DEEPSLEEP;
    uint64_t wake_keys=waking?esp_sleep_get_ext1_wakeup_status():0;
    if(waking){
        ESP_ERROR_CHECK(rtc_gpio_deinit(0));
        ESP_ERROR_CHECK(rtc_gpio_deinit(18));
    }
    ESP_ERROR_CHECK(panel_init());
    cues_init();
    if(waking)gpio_deep_sleep_hold_dis();
    battery_init();
    battery_poll(millis());
    gpio_config_t keys={.pin_bit_mask=(1ULL<<0)|(1ULL<<18)|(1ULL<<39),
        .mode=GPIO_MODE_INPUT,.pull_up_en=GPIO_PULLUP_ENABLE};
    ESP_ERROR_CHECK(gpio_config(&keys));
    if(!open_catalog(&catalog,start,end-start)){ESP_LOGE(TAG,"Bad catalog");return;}
    jobs=xQueueCreate(1,sizeof(panel_job_t));results=xQueueCreate(1,sizeof(esp_err_t));
    if(!jobs || !results || xTaskCreate(worker,"panel",5120,NULL,4,NULL)!=pdPASS){
        ESP_LOGE(TAG,"Panel task unavailable");return;
    }
    ui.study.seed=esp_random();
    ui.dashboard=true;
    bool intact=waking && retained.crc==checksum() && retained.base<PAGE_COUNT && retained.word<catalog.words;
    const char *restore_reason=!waking?"boot":!intact?"rtc-invalid":"detail";
    if(intact){
        ui.study=retained.study;ui.base=retained.base;ui.saved_word=retained.word;
        if(ui.base==HOME){
            ui.dark=retained.dark;
            ui.battery=retained.battery;
            uint8_t *old=display.buffers[display.active];
            dashboard_draw(old,&retained.feeds,&ui,retained.day,retained.hour,0,true);
            was_dashboard=display.known=esp_rom_crc32_le(0,old,FRAME_BYTES)==retained.image_crc;
            restore_reason=display.known?"home-ok":"image-crc";
            partial_count=retained.partial_count;
        }
    }else memset(&retained,0,sizeof retained);
    restore_view(&ui);
    ESP_LOGI(TAG,"NOTE4C terminal ready: %u cards, wake=%u",catalog.words,(unsigned)wake_keys);
    memory_sample("ready");
    water_session_t water={0};
    if(wake_keys==(1ULL<<0)){
        // Include PSRAM boot time in the hold. A released wake key opens the clock.
        int64_t first=millis();
        while(buttons()==KEY_FRONT && (millis()<HOLD_MS || millis()-first<FILTER_MS))
            vTaskDelay(pdMS_TO_TICKS(POLL_MS));
        if(buttons()==KEY_FRONT)start_water_mode(&water);
    }
    if(!waking){
        for(int i=0;i<600 && !sync_usb();i++)vTaskDelay(pdMS_TO_TICKS(10));
    }
    bool timed=waking && !wake_keys && (esp_sleep_get_wakeup_causes()&(1u<<ESP_SLEEP_WAKEUP_TIMER));
    unsigned fresh=0;
    if(!waking || timed || online_pending())fresh=online_update(&retained.feeds,!waking);
    int rise=360,set=1080;
    time_t epoch;
    civil_time_t date=local_now(&epoch,&rise,&set);
    int minute=date.hour*60+date.minute;
    ui.dark=date.year && (minute<rise || minute>=set);
    if(timed && date.year){
        unsigned pool=PAGE_BIT(PAGE_COUNT)-1;
        scheduled_view(&ui,&catalog,minute,rise,set,pool,fresh<<1,esp_random());
    }
    if(wake_keys && !water.active){
        dim_led();
        cue_play(WAKE);
        ui.base=HOME;restore_view(&ui);
    }
    if(wake_keys==(1ULL<<0) && !water.active)clock_toggle(&ui.input);
    if(wake_keys==(1ULL<<18)){ui.menu=true;ui.manual=true;ui.manual_until=millis()+60000;}
    bool dirty=true,final=false;
    int64_t idle_at=timed?0:millis()+60000;
    int64_t due=millis()+FILTER_MS;
    int64_t batch_end=0;
    unsigned failures=0;
    const char *first_update=NULL;
    bool reported=false;
    for(;;){
        vTaskDelay(pdMS_TO_TICKS(POLL_MS));
        int64_t now=millis();
        if(led_running && now>=led_until)led_off();
        // USB enumeration often misses the first few hundred milliseconds.
        if(!reported && first_update && now>=2500){
            ESP_LOGI(TAG,"Restore=%s first=%s wake=%u",restore_reason,first_update,(unsigned)wake_keys);
            reported=true;
        }
        battery_poll(now);
        bool synced=!water.active && sync_usb();
        if(!water.active && online_pending() && !display.busy){
            online_update(&retained.feeds,true);
            now=millis();synced=true;
            restore_view(&ui);
        }
        date=local_now(&epoch,&rise,&set);
        unsigned mask=buttons();
        unsigned last=ui.keys.stable;
        bool pressed=false;
        if(water.active){
            if(poll_water(&water,mask,now)){
                dirty=true;due=now;
                if(!water.active)idle_at=now;
            }
        }else pressed=terminal_scan(&ui,&catalog,now,mask);
        if(ui.keys.water_requested){
            ui.keys.water_requested=false;
            start_water_mode(&water);
            dirty=true;final=false;due=now;batch_end=0;
            continue;
        }
        if(pressed && (last || mask)){
            dim_led();
            cue_play(((last|mask)&KEY_FRONT)?APPLY:MOVE);
        }
        if(pressed || synced){
            water.ending=false;
            if(synced)ui.dark=date.hour*60+date.minute<rise || date.hour*60+date.minute>=set;
            if(!dirty)batch_end=now+MAX_BATCH_MS;
            dirty=true;
            due=mask==0 && ui.view!=HOME && !ui.input.clock_requested && !ui.input.calendar_requested?now+SETTLE_MS:now;
            if(batch_end && due>batch_end)due=batch_end;
            idle_at=dashboard_idle_deadline(now,last,mask,synced);
            if(idle_at==now)ESP_LOGI(TAG,"Manual timeout: return with sleep icon");
        }
        esp_err_t result;
        if(xQueueReceive(results,&result,0)==pdTRUE){
            display_complete(&display,result==ESP_OK);
            ESP_LOGI(TAG,"Refresh done: %s",esp_err_to_name(result));
            if(result!=ESP_OK){
                was_dashboard=false;
                if(++failures>=2){led_off();ESP_LOGE(TAG,"Stopped after two panel errors");return;}
                due=now+2000;
            }else{
                was_dashboard=requested_dashboard;
                failures=0;
                panel_done(&ui.input,now);
                if(ui.manual)ui.manual_until=now+60000;
                if(!final && !water.active && !water.ending)idle_at=now+60000;
            }
        }
        if(display.busy || now<due)continue;
        if(water.ending && (mask || ui.input.raw_down || ui.input.held))continue;
        if(final && !dirty && display_settled(&display)){
            if(!mask && !ui.input.raw_down && !ui.input.held)sleep_now();
            continue;
        }
        int64_t paint_start=esp_timer_get_time();
        if(!display.queued || dirty){
            action_t action=water.active?IDLE:next_action(&ui.input,now,date.year?(epoch+32400)/60:-1);
            if(action==RESTORE_PAGE && !ui.manual)restore_view(&ui);
            bool resting=!water.active && !ui.manual && !ui.input.calendar_requested && !ui.input.clock_requested &&
                (action==RESTORE_PAGE || (action==SLEEP_READY && now>=idle_at));
            if(!dirty && !resting && action!=SHOW_CLOCK && action!=SHOW_MONTH)continue;
            if(resting && (mask || ui.input.held || ui.input.raw_down)){
                if(action==RESTORE_PAGE)ui.input.pending=IDLE;
                continue;
            }
            final=resting;
            uint8_t *frame=display.buffers[display.active^1];
            requested_dashboard=action==SHOW_CLOCK || (ui.view==HOME && action!=SHOW_MONTH &&
                !ui.input.clock_requested && !ui.input.calendar_requested);
            if(requested_dashboard){
                if(water.active && water.settings.menu && was_dashboard && display.known){
                    // The mixer redraws the complete two-colour strip.
                    memcpy(frame,display.buffers[display.active],FRAME_BYTES);
                }else{
                    if(!ui.menu && !ui.input.clock_requested)ui.battery=battery_read();
                    shown_day=date.year?(epoch+32400)/86400:0;
                    shown_hour=date.hour;
                    dashboard_draw(frame,&retained.feeds,&ui,shown_day,date.hour,date.minute,resting);
                }
                if(water.active){
                    if(water.settings.menu)room_menu(frame,ui.dark,&water.settings);
                    else water_footer(frame,ui.dark,water.marks,water.piece);
                    ESP_LOGI(TAG,"Water marks=%u",water.marks);
                }
            }else if(action==SHOW_MONTH){
                draw_datetime(frame,date,action==SHOW_MONTH,ui.input.month_offset,ui.dark);
            }else if(ui.input.clock_requested || ui.input.calendar_requested){
                dirty=false;continue;
            }else if(ui.view<=FX){
                live_draw(frame,&retained.feeds,&ui,(epoch+32400)/86400,date.hour);
                if(resting)draw_sleep_icon(&ui,frame);
            }else if(ui.view==MONTH){
                draw_datetime(frame,date,true,0,ui.dark);
                if(resting)draw_sleep_icon(&ui,frame);
            }else if(!(resting?render_sleep_page(&catalog,&ui,frame):render_page(&catalog,&ui,frame))){
                ESP_LOGE(TAG,"Invalid frame");return;
            }
            ESP_LOGI(TAG,"Page %d period %d action %d dark %d sleep %d",ui.view,ui.period,action,ui.dark,resting);
            // The inactive buffer now contains the complete target image.
            display.queued=true;
            dirty=false;batch_end=0;
        }
        const uint8_t *old=display.buffers[display.active];
        const uint8_t *job=display_begin(&display);
        if(job){
            // Keep both pixel buffers intact through BUSY, including failed transfers.
            // Leave room for each upcoming tick and removal of the timer.
            unsigned reserve=water.active && !water.settings.menu?water.marks:0;
            bool fast=display.known && was_dashboard && requested_dashboard &&
                      partial_count+reserve<10 && dashboard_encode(transitions,old,job);
            if(!first_update)first_update=fast?"fast":!display.known?"unknown":
                !was_dashboard || !requested_dashboard?"page":partial_count+reserve>=10?"limit":
                memcmp(old,job,170*100)?"top-changed":"lower-colors";
            panel_job_t transfer={fast?transitions:job,fast};
            partial_count=fast?partial_count+1:0;
            ESP_LOGI(TAG,"Dashboard fast=%d count=%u prepare_us=%lld",fast,partial_count,
                     (long long)(esp_timer_get_time()-paint_start));
            xQueueSend(jobs,&transfer,portMAX_DELAY);
        }
        else if(display_settled(&display))panel_done(&ui.input,now);
    }
}
