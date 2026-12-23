#include "vocabulary.h"
#include <string.h>
#include "word_data.h"

enum { COUNT=sizeof(offsets)/sizeof(offsets[0]) };
_Static_assert((int)COUNT<=(int)MAX_WORDS,"Word limit");
unsigned vocab_count(void){return COUNT;}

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

static void box(uint8_t *f,unsigned x,unsigned y,unsigned w,unsigned h,unsigned color){
    for(unsigned i=y;i<y+h && i<300;i++)for(unsigned j=x;j<x+w && j<400;j++){
        unsigned shift=6-2*(j%4);
        uint8_t *p=f+i*100+j/4;
        *p=(*p&~(3u<<shift))|(color<<shift);
    }
}
static unsigned next_id(const uint8_t **p){
    unsigned id=*(*p)++;
    if(id>=128)id=((id&127)<<8)|*(*p)++;
    return id;
}
static const uint8_t *glyph(unsigned id){return font_bits+(id-1)*73;}
static unsigned draw(uint8_t *f,unsigned id,int x,int y,unsigned color,int scale){
    const uint8_t *p=glyph(id);
    for(int i=0;i<24;i++){
        unsigned row=p[1+i*3]|(p[2+i*3]<<8)|(p[3+i*3]<<16);
        for(int j=0;row;j++,row>>=1)
            if(row&1)box(f,x+(j-2)*scale,y+i*scale,scale,scale,color);
    }
    return p[0]*scale;
}
static const uint8_t *skip(const uint8_t *p){while(*p)next_id(&p);return p+1;}
static const uint8_t *outline(uint8_t *frame,const uint8_t *p,int x,int mid,
                              unsigned ink,int size){
    const uint16_t *map=size==30?face_30:size==24?face_24:face_19;
    int top=mid-(size*7/10);
    while(*p){
        const uint8_t *shape=outline_bits+201*map[next_id(&p)];
        for(int row=0;row<40;row++){
            for(int col=0;col<5;col++){
                unsigned bits=shape[1+row*5+col];
                for(int bit=0;bits;bit++,bits>>=1)
                    if(bits&1)box(frame,x+col*8+bit-3,top+row,1,1,ink);
            }
        }
        x+=shape[0];
    }
    return p+1;
}
static int width(const uint8_t *p){
    int w=0;
    while(*p)w+=glyph(next_id(&p))[0];
    return w;
}
static const uint8_t *line(uint8_t *f,const uint8_t *p,int x,int mid,unsigned ink,int scale){
    while(*p)x+=draw(f,next_id(&p),x,mid-11*scale,ink,scale);
    return p+1;
}
static int number(uint8_t *f,unsigned value,int x,int ink){
    if(value>=10)x=number(f,value/10,x,ink);
    return x+draw(f,DIGIT+value%10,x,264,ink,1);
}
bool draw_word(uint8_t *f,unsigned id,bool dark){
    if(id>=COUNT)return false;
    unsigned ink=dark?1:0;
    memset(f,dark?0:0x55,30000);
    const uint8_t *p=strings+offsets[id];
    const uint8_t *pos=skip(p);
    int right=388-width(pos);
    outline(f,p,12,20,ink,heading_size[id]);
    p=line(f,pos,right,22,ink,1);
    p=outline(f,p,13,50,ink,19);
    p=line(f,p,13,76,dark?2:3,1);
    p=line(f,p,13,101,ink,1);
    p=line(f,p,13,125,ink,1);
    box(f,13,142,374,2,ink);
    bool wrap=*skip(p)!=0;
    p=line(f,p,13,wrap?163:173,ink,1);
    p=line(f,p,13,187,ink,1);
    bool wrap_ja=*skip(p)!=0;
    p=line(f,p,13,wrap_ja?211:(wrap?222:214),ink,1);
    line(f,p,13,234,ink,1);
    box(f,10,249,380,2,ink);
    line(f,strings+GUIDE,13,275,ink,1);
    int x=385-(COUNT>=1000?8:6)*glyph(DIGIT)[0]-glyph(SLASH)[0]-10;
    int digits=COUNT>=1000?1000:100;
    for(int v=digits;v>1 && id+1<(unsigned)v;v/=10)x=number(f,0,x,ink);
    x=number(f,id+1,x,ink);
    x+=draw(f,SLASH,x+5,264,ink,1)+10;
    number(f,COUNT,x,ink);
    return true;
}
