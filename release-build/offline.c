// Offline adapter for the same button, sleep and full-refresh paths as the device.
#include "live.h"
#include "online.h"
#include "cues.h"
#include "panel.h"
#include "datetime_ui.h"
#include <string.h>
#include <time.h>

extern const uint8_t cards[] asm("_binary_cards_bin_start");
extern const uint8_t cards_end[] asm("_binary_cards_bin_end");
extern const uint8_t menu[] asm("_binary_menu_bin_start");

#ifdef N4C_WEATHER
#include "weather.h"
#else
bool online_usb(uint8_t c) { return false; }
bool online_pending(void) { return false; }
unsigned online_update(feeds_t *f, bool cold) { return 0; }
#endif
#ifndef N4C_TONES
void cues_init(void) {}
void cues_stop(void) {}
void cue_play(enum cue cue) {}
#endif
#ifdef N4C_NO_AUDIO
bool water_start(int level,unsigned *piece) { return false; }
void water_environment(unsigned mask) {}
bool water_active(void) { return false; }
unsigned water_progress(void) { return 0; }
void water_volume(int level) {}
void water_footer(uint8_t *frame,bool dark,unsigned remaining,unsigned piece) {}
#ifdef N4C_ROOM_SETTINGS
void room_menu(uint8_t *frame,bool dark,const room_settings_t *settings) {}
#endif
#endif
bool dashboard_encode(uint8_t *tx, const uint8_t *prev, const uint8_t *next) {
#ifdef N4C_DASHBOARD
    // The bottom 120 rows are the two-ink menu. Never encode a changed top.
    if(memcmp(prev,next,18000))return false;
    for(int i=18000;i<FRAME_BYTES;i++)if((prev[i]|next[i])&0x55)return false;
    for(int i=0;i<18000;i++){
        uint8_t high=(next[i]|(next[i]<<1))&0xaa;
        tx[i]=high|(high>>1);
    }
    for(int i=18000;i<FRAME_BYTES;i++)tx[i]=prev[i]|(next[i]>>1);
    return true;
#else
    return false;
#endif
}
#ifndef N4C_DASHBOARD
esp_err_t panel_partial(const uint8_t *transitions) { return ESP_ERR_NOT_SUPPORTED; }
#endif

void live_draw(uint8_t *frame, const feeds_t *f, const terminal_t *ui, int day, int hour) {
    catalog_t catalog;
    if (!open_catalog(&catalog, cards, cards_end - cards) ||
        !render_page(&catalog, ui, frame)) memset(frame, 0x55, FRAME_BYTES);
#ifdef N4C_WEATHER
    if (ui->view==HOME || ui->view==FORECAST) weather_view(frame,f,ui,day,hour);
    if (ui->view>=EQUITY && ui->view<=FX) market_view(frame,f,ui,day);
#endif
}

void dashboard_draw(uint8_t *frame, const feeds_t *f, const terminal_t *ui,
                    int day, int hour, int minute, bool resting) {
    if (ui->input.clock_requested) {
        civil_time_t date = {0};
        time_t midnight = (time_t)day * 86400;
        struct tm local;
        if (day > 0 && gmtime_r(&midnight, &local)) {
            date = (civil_time_t){local.tm_year+1900, local.tm_mon+1,
                                  local.tm_mday, hour, minute};
        }
        draw_datetime(frame, date, false, 0, ui->dark);
        return;
    }
    live_draw(frame, f, ui, day, hour);
    if (!ui->menu && ui->battery.percent >= 0 && ui->battery.percent <= 100) {
        // Aligned groups of four pixels. An empty outline represents 0%.
        int bars = (ui->battery.percent * 5 + 99) / 100;
        for (int y = 12; y < 28; y++) {
            uint8_t *p = frame + 100*y + 57;
            memset(p, 0x55, 12);
            if (y >= 14 && y < 26) {
                memset(p+1, 0, 10);
                for (int i = 0; i < bars; i++) p[1+2*i] = 0xaa;
            }
            if (y >= 16 && y < 24) p[12] = 0x55;
        }
    }
    // The lower 120 rows contain one of six menu selections.
    if (ui->menu && ui->selection < 6)
        memcpy(frame + 18000, menu + ui->selection * 12000, 12000);
    if (resting) draw_sleep_icon(ui, frame);
}
