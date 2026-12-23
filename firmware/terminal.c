#include "terminal.h"
#include <string.h>

// Little-endian count followed by count+1 absolute offsets. Vocabulary is separate.
static uint32_t read32(const uint8_t *p) {
    return p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24);
}
bool open_catalog(catalog_t *c, const uint8_t *data, size_t length) {
    if (!data || length<8) return false;
    unsigned n=read32(data);
    if (n!=FRAME_COUNT || length<4*(n+2) || read32(data+4)!=4*(n+2)) return false;
    for(unsigned i=1;i<=n;i++)
        if(read32(data+4*i)>=read32(data+4*i+4)) return false;
    if(read32(data+4*n+4)!=length) return false;
    *c=(catalog_t){data,length,vocab_count()};
    return true;
}

bool render_page(const catalog_t *c, const terminal_t *t, uint8_t *frame) {
    if (t->view>=PAGE_COUNT || t->word>=c->words) return false;
    if(t->view==WORD) return draw_word(frame,t->word,t->dark);
    unsigned index=2*t->view+t->dark;
    if(t->period!=WEEK){
        if(t->view<EQUITY || t->view>FX || (unsigned)t->period>=PERIOD_COUNT)return false;
        index=12+6*(t->period-1)+2*(t->view-EQUITY)+t->dark;
    }
    const uint8_t *ptr=c->data+read32(c->data+4+index*4);
    const uint8_t *end=c->data+read32(c->data+8+index*4);
    unsigned out=0;
    while(ptr<end) {
        uint8_t tag=*ptr++;
        unsigned count=(tag&127)+1;
        if (out+count>FRAME_BYTES) return false;
        if (tag&128) {
            if(ptr==end) return false;
            memset(frame+out,*ptr++,count);
        } else {
            if((size_t)(end-ptr)<count) return false;
            memcpy(frame+out,ptr,count);
            ptr+=count;
        }
        out+=count;
    }
    if(out!=FRAME_BYTES) return false;
    return true;
}

static enum period initial_period(enum page view){
    return view>=EQUITY && view<=FX ? ONE_MONTH : WEEK;
}

bool render_sleep_page(const catalog_t *c,const terminal_t *t,uint8_t *frame){
    const controller_t *ui=&t->input;
    if(t->manual || t->view!=t->base || t->period!=initial_period(t->view) || ui->held || ui->raw_down ||
       ui->clock_requested || ui->calendar_requested ||
       (ui->pending!=RESTORE_PAGE && (ui->pending!=IDLE || ui->panel_clock)) ||
       !render_page(c,t,frame))return false;
    draw_sleep_icon(t,frame);
    return true;
}
void draw_sleep_icon(const terminal_t *t,uint8_t *frame){
    // Crescent with a small Z. Reserve the gap between labels, not a new row.
    static const char icon[16][19]={
        "......##..........",
        "....###....#######",
        "...###.....#######",
        "..####.........##.",
        ".####.........##..",
        ".####........##...",
        "#####.......##....",
        "######.....#######",
        "######.....#######",
        ".######...........",
        ".########.....##..",
        "..#############...",
        "...###########....",
        "....#########.....",
        "......#####.......",
        ".................."
    };
    unsigned x=t->view==HOME?309:t->view==MONTH?191:t->view==WORD?215:256;
    unsigned y=t->view==WORD?268:t->view==HOME?10:12;
    unsigned ink=t->view==WORD && !t->dark?0:2;
    for(unsigned j=0;j<16;j++)for(unsigned i=0;i<18;i++){
        if(icon[j][i]!='#')continue;
        unsigned shift=6-2*((x+i)%4);
        uint8_t *p=frame+100*(y+j)+(x+i)/4;
        *p=(*p&~(3u<<shift))|(ink<<shift);
    }
}

unsigned minutes_to_update(unsigned now,unsigned sunrise,unsigned sunset) {
    unsigned best=1440;
    for(unsigned i=0;i<sizeof(update_hours)/sizeof(update_hours[0])+2;i++){
        unsigned target=i==0?sunrise:i==1?sunset:update_hours[i-2]*60;
        if(quiet_minute(target))continue;
        unsigned delta=(target+1440-now)%1440;
        if(delta && delta<best) best=delta;
    }
    return best;
}
void scheduled_view(terminal_t *t,const catalog_t *c,unsigned minute,
                    unsigned sunrise,unsigned sunset,unsigned available,
                    unsigned fresh,uint32_t random) {
    if(quiet_minute(minute))return;
    t->dark=minute<sunrise || minute>=sunset;
    if(!scheduled_minute(minute) && (unsigned)t->base<PAGE_COUNT)return;
    t->base=choose_page(minute/60,available,fresh,t->base,random);
    if(t->base==WORD)
        t->saved_word=study_draw(&t->study,c->words,random*2654435761u);
    if(!t->manual) restore_view(t);
}
void restore_view(terminal_t *t) {
    t->menu=false;
    t->period=initial_period(t->base);
    t->manual_until=0;
    t->view=t->base;
    t->word=t->saved_word;
    t->manual=false;
}
void browse(terminal_t *t,const catalog_t *c,int direction) {
    if(direction!=1 && direction!=-1) return;
    if(t->view==WORD) {
        t->word=study_move(&t->study,c->words,direction);
        if(!t->manual) t->saved_word=t->word;
        return;
    }
    t->manual=true;
    if(t->view==HOME || t->view==MONTH) t->view=FORECAST;
    else if(t->view==FX && direction>0) t->view=WORD;
    else if(t->view==FORECAST && direction<0) t->view=WORD;
    else t->view=(enum page)(t->view+direction);
    t->period=initial_period(t->view);
    if(t->view==WORD)t->word=study_move(&t->study,c->words,0);
}

static void dashboard_key(terminal_t *t,const catalog_t *c,unsigned key,bool held,int64_t now){
    controller_t *in=&t->input;
    int step=key==KEY_UP?-1:1;
    if(t->menu){
        if(key!=KEY_FRONT)t->selection=(t->selection+6+step)%6;
        else if(held)restore_view(t);
        else{
            static const enum page targets[]={FORECAST,EQUITY,GOLD,FX,WORD,MONTH};
            t->view=targets[t->selection];
            t->period=initial_period(t->view);
            t->menu=false;
            if(t->view==WORD)t->word=study_draw(&t->study,c->words,t->study.seed^(uint32_t)now);
            if(t->view==MONTH){t->manual=false;calendar_press(in,-1);}
        }
    }else if(in->calendar_requested || in->clock_requested){
        if(key==KEY_FRONT){clock_toggle(in);restore_view(t);}
        else if(in->calendar_requested)calendar_press(in,step);
    }else if(t->manual){
        if(key==KEY_FRONT){
            if(held && t->view>=EQUITY && t->view<=FX)t->period=(t->period+1)%PERIOD_COUNT;
            else restore_view(t);
        }else if(t->view==WORD)t->word=study_move(&t->study,c->words,step);
        else if(t->view>=EQUITY && t->view<=FX)t->view=EQUITY+(t->view-EQUITY+step+3)%3;
    }else{
        if(key==KEY_FRONT && held){t->keys.water_requested=true;return;}
        t->base=HOME;restore_view(t);
        if(key==KEY_FRONT)clock_toggle(in);
        else if(key==KEY_UP)calendar_press(in,-1);
        else{t->manual=true;t->menu=true;t->selection=0;}
    }
    if(t->manual)t->manual_until=now+60000;
}
static bool handle_key(terminal_t *t,const catalog_t *c,unsigned key,bool held,int64_t now){
    if(t->dashboard){dashboard_key(t,c,key,held,now);return true;}
    controller_t *ui=&t->input;
    if(key==KEY_FRONT){
        if(held && !ui->calendar_requested && !ui->clock_requested &&
           t->view>=EQUITY && t->view<=FX){
            t->manual=true;
            t->period=(t->period+1)%PERIOD_COUNT;
        } else if(t->manual) restore_view(t);
        else clock_toggle(ui);
    } else {
        int direction=key==KEY_UP?-1:1;
        if(ui->calendar_requested || (!t->manual && key==KEY_UP &&
           (ui->clock_requested || t->view!=WORD))){
            calendar_press(ui,direction);
        } else {
            if(ui->clock_requested)clock_toggle(ui);
            if(!t->manual && (t->view!=WORD || ui->panel_clock))
                t->view=t->base==FORECAST?FORECAST:HOME;
            browse(t,c,direction);
        }
    }
    if(t->manual)t->manual_until=now+60000;
    return true;
}

bool terminal_scan(terminal_t *t,const catalog_t *c,int64_t now,unsigned mask){
    keys_t *k=&t->keys;
    mask&=KEY_FRONT|KEY_UP|KEY_DOWN;
    if(k->raw!=mask){k->raw=mask;k->changed=now;}
    t->input.raw_down=mask!=0 || !k->armed || now-k->changed<FILTER_MS;
    t->input.held=mask!=0 || t->manual;
    if(mask&(mask-1))k->blocked=true;
    if(now-k->changed>=FILTER_MS){
        unsigned last=k->stable;
        k->stable=mask;
        if(!mask){
            t->input.raw_down=false;
            bool send=k->armed && !k->blocked && last;
            k->armed=true;
            k->blocked=false;
            if(send){
                handle_key(t,c,last,k->changed-k->pressed>=HOLD_MS,now);
                t->input.held=t->manual;
                return true;
            }
        } else if(mask!=last){
            if(last)k->blocked=true;
            k->pressed=k->changed;
        }
    }
    if(k->armed && !k->blocked && mask && mask==k->stable && now-k->pressed>=HOLD_MS){
        k->blocked=true; // consume release, including the exact 800 ms boundary
        return handle_key(t,c,mask,true,now);
    }
    if(!mask && !k->stable && t->manual && t->manual_until && now>=t->manual_until){
        restore_view(t);
        t->input.held=false;
        return true;
    }
    return false;
}

void display_turn(display_t *d,int64_t now){
    if(!d->deferred)d->limit_ms=now+MAX_BATCH_MS;
    d->deferred=true;
    d->queued=false;
    d->due_ms=now+SETTLE_MS;
    if(d->due_ms>d->limit_ms)d->due_ms=d->limit_ms;
}
bool display_pump(display_t *d,const catalog_t *c,const terminal_t *t,int64_t now){
    if(!d->deferred || d->busy || now<d->due_ms)return true;
    if(!render_page(c,t,d->buffers[d->active^1]))return false;
    d->deferred=false;
    d->queued=true;
    return true;
}
bool display_settled(const display_t *d){
    return d->known && !d->busy && !d->queued && !d->deferred;
}
void display_queue(display_t *d,const uint8_t *image){
    d->deferred=false; // clock, scheduled updates and explicit restores take precedence
    memcpy(d->buffers[d->active^1],image,FRAME_BYTES);
    d->queued=true;
}
const uint8_t *display_begin(display_t *d){
    if(d->busy || !d->queued)return NULL;
    d->queued=false;
    if(d->known && !memcmp(d->buffers[0],d->buffers[1],FRAME_BYTES))return NULL;
    d->active^=1;
    d->busy=true;
    return d->buffers[d->active];
}
void display_complete(display_t *d,bool success){
    if(!d->busy)return;
    d->known=success;
    d->busy=false;
    if(!success && !d->queued && !d->deferred) {
        d->active^=1;
        d->queued=true;
    }
}
