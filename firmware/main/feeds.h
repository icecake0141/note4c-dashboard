#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
enum { WEATHER_DATA, WORLD_DATA, GOLD_DATA, FX_DATA, SOURCES, POINTS=160 };
typedef struct {
    uint16_t day[POINTS];
    uint32_t price[POINTS]; // yen, or hundredths for USD/JPY
    int n;
} series_t;
typedef struct {
    int day,rise,set,code,lo,hi,rain;
    int8_t temp[24],prob[24];
} forecast_t;
typedef struct {
    forecast_t days[2];
    series_t quotes[3];
    int slot[SOURCES];
    unsigned valid;
} feeds_t;
typedef struct {
    char line[4096];
    int len,kind,phase,rows;
    bool failed,fx_direct;
    double jpy[POINTS];
    series_t history;
} parser_t;
int day_number(int y,int m,int d);
void feed_chunk(parser_t *p,const char *data,size_t n);
bool feed_finish(parser_t *p,feeds_t *out,int today);
unsigned due_sources(const feeds_t *f,int today,int hour);
void mark_attempt(feeds_t *f,int day,int hour,unsigned bits);
