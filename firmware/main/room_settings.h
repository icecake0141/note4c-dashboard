#pragma once
#include <stdint.h>
#include <stdbool.h>
// bits 0..3: ambiences, bit 4: music, bits 5..8: nine balance positions.
enum { ROOM_DEFAULT=15+16+(4<<5), ROOM_BALANCE=5 };
typedef struct {
    unsigned value,row,raw,ticks,pending;
    bool menu,editing,armed;
} room_settings_t;
static inline bool room_valid(unsigned value){return value<(9u<<5);}
enum room_action {ROOM_NONE,ROOM_DRAW,ROOM_STOP,ROOM_LOUDER,ROOM_SOFTER};
// 10 ms polling. Commit short presses on release to avoid stray volume
// steps on staggered chords. A held front key never generates a short press.
static inline enum room_action room_scan(room_settings_t *s,unsigned mask){
    if(mask!=s->raw){s->raw=mask;s->ticks=0;}
    if(s->ticks<100)s->ticks++;
    if(!mask && s->ticks==4){
        unsigned key=s->pending;
        s->pending=0;
        bool ready=s->armed;
        s->armed=true;
        if(!ready || !key)return ROOM_NONE;
        if(!s->menu)return key==2?ROOM_LOUDER:ROOM_SOFTER;
        if(key==1){
            if(s->row==ROOM_BALANCE)s->editing=!s->editing;
            else s->value^=1u<<s->row;
        }else if(s->editing){
            if(key==2 && (s->value>>5)<8)s->value+=32;
            if(key==4 && (s->value>>5)>0)s->value-=32;
        }else s->row=(s->row+(key==2?5:1))%6;
        return ROOM_DRAW;
    }
    if(!s->armed)return ROOM_NONE;
    if(mask && (mask&(mask-1))){
        s->pending=0;
        if(mask!=6){s->armed=false;return ROOM_NONE;}
    }else if(mask && s->ticks==4)s->pending=mask;
    if(mask==6 && s->ticks==30){
        s->armed=false;s->menu=!s->menu;s->editing=false;
        return ROOM_DRAW;
    }
    if(mask==1 && s->menu && s->ticks==80){
        s->armed=false;s->menu=false;s->editing=false;
        return ROOM_DRAW;
    }
    if(mask==1 && !s->menu && s->ticks==4){s->armed=false;return ROOM_STOP;}
    return ROOM_NONE;
}
