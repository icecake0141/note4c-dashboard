#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef enum { BAT_UNKNOWN, BAT_ONLY, BAT_CHARGING, BAT_FULL } charge_t;
typedef struct { int percent; charge_t state; } battery_t;
typedef struct { int64_t since; unsigned pins; bool sampled; } power_filter_t;

// NOTE4C reference ReadBatteryStatus, in millivolts. This is an estimate.
static inline int battery_percent(int mv){
    if(mv<2500 || mv>4500)return -1;
    int p=(-mv*mv+9016*mv-19189000)/10000;
    return p<0?0:p>100?100:p;
}
static inline charge_t charge_observe(power_filter_t *s,int64_t now,bool detect_low,bool full_high){
    unsigned pins=(unsigned)detect_low | ((unsigned)full_high<<1);
    if(!s->sampled || pins!=s->pins){
        s->sampled=true;s->pins=pins;s->since=now;
    }
    if(now-s->since<400)return BAT_UNKNOWN;
    if(!detect_low)return BAT_ONLY;
    return full_high?BAT_FULL:BAT_CHARGING;
}
void battery_init(void);
void battery_poll(int64_t now);
battery_t battery_read(void);
