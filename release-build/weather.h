#pragma once
#include "live.h"
int weather_status(void);
unsigned market_mask(void);
enum { UNSET, WAITING, WIFI_ERROR, CLOCK_ERROR, FETCH_ERROR, CURRENT };
void weather_view(uint8_t *frame,const feeds_t *feeds,const terminal_t *ui,int day,int hour);
void market_view(uint8_t *frame,const feeds_t *feeds,const terminal_t *ui,int day);
