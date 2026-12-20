#include "vocabulary.h"
#include <string.h>

static unsigned current(const study_t *s){
    return s->history[(s->start+s->cursor)%HISTORY_SIZE];
}

unsigned study_draw(study_t *s,unsigned count,uint32_t random){
    if(!count || count>MAX_WORDS) return MAX_WORDS;
    bool new_round=s->remaining==0;
    if(new_round){
        memset(s->seen,0,sizeof(s->seen));
        s->remaining=count;
    }
    unsigned omit=count;
    if(new_round && s->length && count>1)
        omit=s->history[(s->start+s->length-1)%HISTORY_SIZE];
    unsigned rank=((uint64_t)random*(s->remaining-(omit<count)))>>32;
    unsigned id;
    for(id=0;id<count;id++){
        if(id==omit || (s->seen[id/8]&(1u<<(id%8))))continue;
        if(!rank)break;
        rank--;
    }
    if(id==count)return MAX_WORDS;
    s->seen[id/8]|=1u<<(id%8);
    s->remaining--;
    if(s->length==HISTORY_SIZE)s->start=(s->start+1)%HISTORY_SIZE;
    else s->length++;
    s->cursor=s->length-1;
    s->history[(s->start+s->cursor)%HISTORY_SIZE]=id;
    return id;
}

unsigned study_move(study_t *s,unsigned count,int direction){
    if(s->length && (direction<=0 || s->cursor+1<s->length)){
        if(direction<0 && s->cursor)s->cursor--;
        if(direction>0)s->cursor++;
        return current(s);
    }
    s->seed=1664525u*s->seed+1013904223u;
    return study_draw(s,count,s->seed);
}
