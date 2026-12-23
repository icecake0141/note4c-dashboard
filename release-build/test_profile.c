// Host-only protocol and two-day response test. All inputs are synthetic.
#include "profile.h"
#include "feeds.h"
#include <assert.h>
#include <stdio.h>
#ifdef TEST_WEATHER_DISPLAY
#include "weather.h"
int weather_status(void){return CURRENT;}
unsigned market_mask(void){return 14;}
static void render(const feeds_t *f,int day) {
    terminal_t ui={.view=HOME};
    static uint8_t frame[FRAME_BYTES];
    for(int i=0;i<4;i++){
        feeds_t state=*f;
        if(i==0) state=(feeds_t){0};
        ui.view=i<2?HOME:FORECAST;
        ui.dark=i==3;
        memset(frame,0xaa,sizeof frame);
        weather_view(frame,&state,&ui,day,i==3?19:12);
        assert(fwrite(frame,1,sizeof frame,stdout)==sizeof frame);
    }
}
#endif

static void response(void) {
    feeds_t f={0};
    parser_t p={.kind=WEATHER_DATA};
    const char *start="{\"utc_offset_seconds\":32400,\"hourly\":{\"temperature_2m\":[";
    feed_chunk(&p,start,strlen(start));
    for (int i=0;i<48;i++) feed_chunk(&p,i?",12":"12",i?3:2);
    const char *mid="],\"precipitation_probability\":[";
    feed_chunk(&p,mid,strlen(mid));
    for (int i=0;i<48;i++) feed_chunk(&p,i?",30":"30",i?3:2);
    const char *end="]},\"daily\":{\"temperature_2m_min\":[3,5],\"temperature_2m_max\":[16,20],"
        "\"weather_code\":[1,61],\"precipitation_probability_max\":[30,80],"
        "\"sunrise\":[\"2030-01-01T06:12\",\"2030-01-02T06:13\"],"
        "\"sunset\":[\"2030-01-01T17:12\",\"2030-01-02T17:13\"]}}";
    feed_chunk(&p,end,strlen(end));
    int day=day_number(2030,1,1);
    assert(feed_finish(&p,&f,day));
    assert(f.valid==1 && f.days[1].hi==20 && f.days[0].prob[6]==30);
#ifdef TEST_WEATHER_DISPLAY
    render(&f,day);
#endif
    assert(!feed_finish(&p,&f,day+1));
    mark_attempt(&f,day,10,1);
    assert(!(due_sources(&f,day,17)&1) && (due_sources(&f,day,18)&1));
}

int main(void) {
#ifdef TEST_WEATHER_DISPLAY
    freopen("weather-test.raw","wb",stdout);
#endif
    response();
#ifdef TEST_WEATHER_DISPLAY
    return 0;
#endif
    setup_rx_t rx={0};
    weather_profile_t p={0};
    assert(profile_byte(&rx,'T',&p)==OTHER);
    assert(profile_byte(&rx,'?',&p)==QUERY);
    assert(profile_byte(&rx,'V',&p)==MORE);
    assert(profile_byte(&rx,'\n',&p)==INVALID);
    int c, lines=0;
    while ((c=getchar())!=EOF) {
        enum setup_event event=profile_byte(&rx,(uint8_t)c,&p);
        if (c!='\n') { assert(event==MORE); continue; }
        if (lines==0) {
            assert(event==SAVE && p.lat==-1235 && p.lon==4567);
            assert(!strcmp((const char*)p.password,"test-only"));
        } else if (lines==1) assert(event==CLEAR);
        else assert(event==INVALID);
        setup_rx_t empty={0};
        assert(!memcmp(&rx,&empty,sizeof rx));
        lines++;
    }
    assert(lines==6);
    puts("PASS USB v3 wire format, checksums, ranges, clearing and weather response");
}
