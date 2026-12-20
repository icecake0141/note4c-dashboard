#include "../firmware/controller.h"
#include "../firmware/schedule.h"
#include "../firmware/power_stats.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    power_log_t log={0};
    assert(!recent_cycle(&log,0));
    assert(!save_cycle(&log,(power_cycle_t){.awake_ms=10,.draw_ms=6,.radio_ms=5}));
    for(unsigned i=0;i<70;i++)
        assert(save_cycle(&log,(power_cycle_t){.awake_ms=15000,.draw_ms=11000,.sleep_s=i}));
    assert(recent_cycle(&log,0)->sleep_s==69 && recent_cycle(&log,31)->sleep_s==38);
    assert(!recent_cycle(&log,32));
    assert(update_hours[0]==5);
    assert(choose_page(8,127,0,HOME,0)==FORECAST);
    assert(choose_page(10,127,0,HOME,0)==WORD);
    assert(choose_page(22,127,0,HOME,UINT32_MAX)!=WORD);
    assert(choose_page(12,127,0,FX,0)==MONTH);
    assert(choose_page(5,127,0,HOME,0)!=HOME);
    unsigned slots=0,connections=0;
    for(unsigned m=0;m<1440;m++){
        slots+=scheduled_minute(m);
        connections+=fetch_plan(m)!=0;
        if(fetch_plan(m))assert(scheduled_minute(m));
        if(quiet_minute(m))assert(!scheduled_minute(m));
    }
    assert(slots==8 && connections==3);
    assert(fetch_plan(300)==(FETCH_WEATHER|FETCH_FX));
    assert(fetch_plan(1080)==FETCH_WEATHER && fetch_plan(1200)==FETCH_FUNDS);
    assert(choose_page(5,127,0,WORD,0)==HOME);
    assert(choose_page(18,127,0,WORD,0)==FORECAST);
    assert(choose_page(20,127,PAGE_BIT(GOLD),WORD,0)==GOLD);
    assert(choose_page(20,127,0,WORD,0)==HOME);
    assert(choose_page(12,0,0,WORD,0)==WORD);
    for(unsigned mask=0;mask<128;mask++) {
        enum page p=choose_page(15,mask,0,FX,UINT32_MAX);
        assert(p!=FX && (p==WORD || (mask & PAGE_BIT(p))));
    }
    controller_t c = {.page=3, .held=true, .raw_down=true};
    clock_toggle(&c); // wake: count the press once
    button_sample(&c, 90, true);
    assert(next_action(&c, 90, 1439) == SHOW_CLOCK);
    button_sample(&c, 100, false);
    button_sample(&c, 140, false);
    panel_done(&c, 2000);
    for (int t=2001; t<61000; ++t) assert(next_action(&c,t,1439)==IDLE);
    assert(next_action(&c,61000,1440)==SHOW_CLOCK);
    assert(next_action(&c,62000,1440)==IDLE);
    panel_done(&c,63000);
    assert(next_action(&c,63000,1440)==RESTORE_PAGE && c.page==3);
    panel_done(&c,74000);
    assert(next_action(&c,74000,1440)==SLEEP_READY);
    button_sample(&c,75000,true);
    button_sample(&c,75010,false);
    button_sample(&c,75020,true);
    assert(next_action(&c,75059,-1)==IDLE);
    button_sample(&c,75060,true);
    assert(next_action(&c,75060,-1)==SHOW_CLOCK);
    button_sample(&c,75100,false);
    button_sample(&c,75140,false);
    button_sample(&c,75200,true);
    button_sample(&c,75240,true);
    panel_done(&c,76000);
    assert(next_action(&c,76000,1441)==RESTORE_PAGE);
    panel_done(&c,88000);
    assert(next_action(&c,88000,1441)==IDLE);
    button_sample(&c,89000,false);
    button_sample(&c,89040,false);
    assert(next_action(&c,89040,1441)==SLEEP_READY);
    calendar_press(&c,-1);
    assert(next_action(&c,90000,1500)==SHOW_MONTH && c.month_offset==0);
    calendar_press(&c,-1);
    panel_done(&c,93000);
    assert(next_action(&c,93001,1500)==SHOW_MONTH && c.month_offset==-1);
    panel_done(&c,96000);
    assert(next_action(&c,98000,1501)==IDLE);
    calendar_press(&c,1);
    assert(next_action(&c,99000,1501)==SHOW_MONTH && c.month_offset==0);
    panel_done(&c,100000);
    assert(next_action(&c,159999,1502)==IDLE);
    assert(next_action(&c,160000,1502)==RESTORE_PAGE);
    puts("PASS clock, calendar, midnight, timeout, busy, debounce, wake and restore");
}
