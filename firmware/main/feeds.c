#include "feeds.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

int day_number(int y,int m,int d){
    static const int before[]={0,31,59,90,120,151,181,212,243,273,304,334};
    if(y<1970 || y>2099 || m<1 || m>12 || d<1 || d>31)return 0;
    int start=before[m-1]+(m>2 && y%4==0);
    if(start+d>(m==12?365:before[m])+(m>=2 && y%4==0))return 0;
    return (y-1970)*365+(y-1969)/4+start+d-1;
}
static int parse_day(const char *s){
    int y,m,d;
    return sscanf(s,"%4d%*1[-/]%2d%*1[-/]%2d",&y,&m,&d)==3?day_number(y,m,d):0;
}
static int slot(int day,int h,int k){
    int start=k==WEATHER_DATA && h>=18?18:k==WORLD_DATA || k==GOLD_DATA?20:5;
    return (day-(h<start))*24+start;
}
unsigned due_sources(const feeds_t *f,int day,int h){
    unsigned mask=0;
    for(int k=0;k<SOURCES;k++)
        if(f->slot[k]!=slot(day,h,k))mask|=1u<<k;
    return mask;
}
void mark_attempt(feeds_t *f,int day,int hour,unsigned bits){
    for(int k=0;k<SOURCES;k++)if(bits&(1u<<k))f->slot[k]=slot(day,hour,k);
    f->valid&=~bits;
}
static bool push(series_t *q,int day,double price){
    if(day<1 || day>65535 || !(price>=1 && price<1000000) ||
       (q->n && day<=q->day[q->n-1]))return false;
    if(q->n==POINTS){
        q->n--;
        memmove(q->day,q->day+1,q->n*sizeof(*q->day));
        memmove(q->price,q->price+1,q->n*sizeof(*q->price));
    }
    q->day[q->n]=day;
    q->price[q->n++]=(uint32_t)(price+.5);
    return true;
}
static bool csv(parser_t *p){
    series_t *q=&p->history;
    char *s=p->line;
    if(p->kind==WORLD_DATA){
        if(p->rows++==0)return strstr(s,"\x83\x49\x81\x5b\x83\x8b\x81\x45\x83\x4a\x83\x93\x83\x67\x83\x8a\x81\x5b")!=NULL;
        if(p->rows==2)return strstr(s,"\x8a\xee\x8f\x80\x89\xbf\x8a\x7a")!=NULL;
        char *end;
        if(strlen(s)<13 || s[10]!=',')return false;
        double value=strtod(s+11,&end);
        return *end==',' && push(q,parse_day(s),value);
    }
    if(p->kind==FX_DATA && p->fx_direct){
        if(p->rows++==0)return !strcmp(s,"date,base,quote,rate");
        if(strlen(s)<20 || s[4]!='-' || s[7]!='-' || strncmp(s+10,",USD,JPY,",9))return false;
        char *end;
        double rate=strtod(s+19,&end);
        if(*end || !push(q,parse_day(s),rate*100))return false;
        p->phase=q->n;
        return true;
    }
    if(p->rows++==0)return strstr(s,"TIME_PERIOD,OBS_VALUE")!=NULL;
    bool yen=strncmp(s,"EXR.D.JPY.EUR.SP00.A,",21)==0;
    if(!yen && strncmp(s,"EXR.D.USD.EUR.SP00.A,",21)!=0)return false;
    for(int i=0;i<6;i++){
        s=strchr(s,',');
        if(!s)return false;
        s++;
    }
    int day=parse_day(s);
    if(!day || strlen(s)<12 || s[10]!=',')return false;
    char *end;
    double rate=strtod(s+11,&end);
    if(!(rate>0 && rate<10000) || (*end && *end!=','))return false;
    if(yen){
        if(p->phase || p->phase+q->n>=POINTS)return false;
        p->jpy[q->n]=rate;
        return push(q,day,1);
    }
    int i=p->phase++;
    if(i>=q->n || day!=q->day[i])return false;
    double cross=100*p->jpy[i]/rate;
    if(!(cross>=1 && cross<1000000))return false;
    q->price[i]=(uint32_t)(cross+.5);
    return true;
}
// Pictet also returns reinvested values. Accept only baseValue for fund 140040.
static bool gold(parser_t *p,char c){
    if(p->phase==0){
        if(p->len>=32){
            if(!strstr(p->line,"\"fundId\":\"140040\""))return false;
            p->phase=1;
        }
    }else if(p->phase==1){
        const char key[]="\"baseValue\":{";
        if(p->len>=(int)sizeof(key)-1 && !strcmp(p->line+p->len-sizeof(key)+1,key)){
            p->phase=2;p->len=0;
        }else if(p->len>=4000){
            memmove(p->line,p->line+3968,32);p->len=32;
        }
    }else if(p->phase==2 && c=='['){
        if(!strstr(p->line,"\"comment\":\"基準価額\"") || !strstr(p->line,"\"data\":["))return false;
        p->phase=3;p->len=0;
    }else if(p->phase==3 && c==']'){
        char *s=p->line;
        if(*s==']'){p->phase=4;return true;}
        if(*s==',')s++;
        if(*s++!='[')return false;
        char *end;
        double stamp=strtod(s,&end);
        if(*end!=',' || !(stamp>1e12 && stamp<4.1e12))return false;
        double nav=strtod(end+1,&end);
        p->len=0;
        return *end==']' && push(&p->history,(int)((stamp+32400000)/86400000),nav);
    }
    return true;
}
void feed_chunk(parser_t *p,const char *data,size_t n){
    for(size_t i=0;i<n && !p->failed;i++){
        if(p->phase==4 && p->kind==GOLD_DATA)return;
        char c=data[i];
        if(c=='\r')continue;
        if(c=='\n' && (p->kind==WORLD_DATA || p->kind==FX_DATA)){
            if(p->len)p->failed=!csv(p);
            p->len=0;continue;
        }
        if(!c || p->len>=(int)sizeof(p->line)-1){p->failed=true;return;}
        p->line[p->len++]=c;p->line[p->len]=0;
        if(p->kind==GOLD_DATA)p->failed=!gold(p,c);
    }
}
static bool numbers(const char *obj,const char *key,int *out,int n,int low,int high){
    const char *s=strstr(obj,key);
    if(!s)return false;
    s+=strlen(key);
    for(int i=0;i<n;i++){
        char *end;
        double v=strtod(s,&end);
        if(s==end || !(v>=low && v<=high) || *end!=(i==n-1?']':','))return false;
        out[i]=(int)lround(v);s=end+1;
    }
    return true;
}
static int solar(const char *s,int i,int day){
    if(!s || !(s=strchr(s,'[')) || strlen(s)<(size_t)(19*(i+1)))return -1;
    s+=2+i*19;
    int h,m;
    if(parse_day(s)!=day || sscanf(s+10,"T%2d:%2d",&h,&m)!=2 || h<0 || h>23 || m<0 || m>59)return -1;
    return h*60+m;
}
static bool weather(const char *s,feeds_t *f,int day){
    const char *d=strstr(s,"\"daily\":{"),*h=strstr(s,"\"hourly\":{");
    int lo[2],hi[2],rain[2],code[2],temp[48],prob[48];
    if(!h || !d || !strstr(s,"\"utc_offset_seconds\":32400,") ||
       !numbers(d,"\"temperature_2m_min\":[",lo,2,-60,60) ||
       !numbers(d,"\"temperature_2m_max\":[",hi,2,-60,60) ||
       !numbers(d,"\"weather_code\":[",code,2,0,99) ||
       !numbers(d,"\"precipitation_probability_max\":[",rain,2,0,100) ||
       !numbers(h,"\"temperature_2m\":[",temp,48,-60,60) ||
       !numbers(h,"\"precipitation_probability\":[",prob,48,0,100))return false;
    for(int i=0;i<2;i++){
        int rise=solar(strstr(d,"\"sunrise\":"),i,day+i);
        int set=solar(strstr(d,"\"sunset\":"),i,day+i);
        if(rise<0 || set<=rise || hi[i]<lo[i])return false;
        forecast_t *w=f->days+i;
        *w=(forecast_t){.day=day+i,.rise=rise,.set=set,.code=code[i],.lo=lo[i],.hi=hi[i],.rain=rain[i]};
        for(int j=0;j<24;j++){w->temp[j]=temp[24*i+j];w->prob[j]=prob[24*i+j];}
    }
    return true;
}
bool feed_finish(parser_t *p,feeds_t *out,int today){
    if(p->kind==WORLD_DATA || p->kind==FX_DATA)feed_chunk(p,"\n",1);
    if(p->failed)return false;
    if(p->kind==WEATHER_DATA){
        if(!weather(p->line,out,today))return false;
    }else{
        series_t *q=&p->history;
        if((p->kind==GOLD_DATA && p->phase!=4) || (p->kind==FX_DATA && p->phase!=q->n)
          || q->n<2 || q->day[q->n-1]>today || q->day[q->n-1]<today-14)return false;
        out->quotes[p->kind-1]=*q;
    }
    out->valid|=1u<<p->kind;
    return true;
}
