#pragma once
#include <stdint.h>
#include <stdbool.h>

// Example schedule in civil time. Call once per timer wake. Restore page after a temporary manual view.
enum page { HOME, FORECAST, EQUITY, GOLD, FX, MONTH, WORD, PAGE_COUNT };
static const unsigned update_hours[] = {5,8,10,12,15,18,20,22};
#define PAGE_BIT(p) (1u << (p))
enum { FETCH_WEATHER=1, FETCH_FX=2, FETCH_FUNDS=4 };
static inline bool scheduled_minute(unsigned minute){
    for(unsigned i=0;i<sizeof(update_hours)/sizeof(*update_hours);i++)
        if(minute==update_hours[i]*60)return true;
    return false;
}
// One connection for all requested datasets. Other slots use cached data.
static inline unsigned fetch_plan(unsigned minute){
    switch(minute){
        case 5*60:return FETCH_WEATHER|FETCH_FX;
        case 18*60:return FETCH_WEATHER;
        case 20*60:return FETCH_FUNDS;
        default:return 0;
    }
}
static inline bool quiet_minute(unsigned minute){
    return minute<300 || minute>=1380;
}
static inline enum page choose_page(unsigned hour, unsigned available,
                                  unsigned new_funds, enum page last, uint32_t random) {
    unsigned pool = (available | PAGE_BIT(WORD)) & (PAGE_BIT(PAGE_COUNT)-1);
    if ((unsigned)last < PAGE_COUNT && (pool & ~PAGE_BIT(last))) pool &= ~PAGE_BIT(last);
    unsigned priority = 0;
    if (hour == 5) priority = PAGE_BIT(HOME);
    if (hour == 8 || hour == 18) priority = PAGE_BIT(FORECAST);
    if (hour == 12) priority = PAGE_BIT(FX) | PAGE_BIT(MONTH);
    if (hour == 10 || hour == 22) {
        // 50% study, 50% random among other available pages.
        if((pool & PAGE_BIT(WORD)) && (pool & ~PAGE_BIT(WORD))){
            if(random<0x80000000u)return WORD;
            pool &= ~PAGE_BIT(WORD);
            random <<= 1;
        }
    }
    if (hour == 20) priority = new_funds & (PAGE_BIT(EQUITY) | PAGE_BIT(GOLD));
    if (priority & pool) pool &= priority;
    unsigned n=0;
    enum page choices[PAGE_COUNT];
    for (unsigned i=0;i<PAGE_COUNT;i++) if (pool & PAGE_BIT(i)) choices[n++]=(enum page)i;
    return choices[((uint64_t)random*n)>>32];
}
