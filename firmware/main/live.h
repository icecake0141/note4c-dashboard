#pragma once
#include "terminal.h"
#include "feeds.h"
#include "room_settings.h"
void room_menu(uint8_t *frame,bool dark,const room_settings_t *settings);
void live_draw(uint8_t *frame,const feeds_t *feeds,const terminal_t *ui,int today,int hour);
void dashboard_draw(uint8_t *out,const feeds_t *feeds,const terminal_t *ui,
                    int today,int hour,int minute,bool resting);
bool dashboard_encode(uint8_t *tx,const uint8_t *prev,const uint8_t *next);
void water_footer(uint8_t *frame,bool dark,unsigned remaining,unsigned piece);
