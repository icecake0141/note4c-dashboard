#include "weather.h"
#include "weather_glyphs.h"
#include <stdio.h>
#include <string.h>

// Generated in this exact order by the weather build.
#define LETTERS " 0123456789-+./%:℃USBWiFipnMtoOeDJYPR今明日天気晴曇雨雪霧雷降水最高低時刻未設定取得失敗接続で見本相場株式世界金為替円週間月半年長押期間変更投信前回比有効データなし"
static int step(const char *p) { return (unsigned char)*p<128?1:3; }
static void label(uint8_t *frame,int x,int y,int ink,const char *text) {
    int width=0;
    for (const char *p=text; *p; p+=step(p)) width+=step(p)==1?14:23;
    x-=width/2;
    for (const char *p=text; *p; p+=step(p)) {
        const char *q=LETTERS;
        unsigned i=0;
        while (*q && strncmp(p,q,step(p))) { q+=step(q); i++; }
        int advance=step(p)==1?14:23;
        if (*q) for (int row=0;row<32;row++) for (int col=0;col<32;col++) {
            if (!(glyphs[i][row] & (1u<<col))) continue;
            int xx=x+advance/2+col-16, yy=y+row-16;
            if ((unsigned)xx>=400 || (unsigned)yy>=300) continue;
            uint8_t *b=frame+100*yy+xx/4;
            int shift=6-2*(xx%4);
            *b=(*b&~(3<<shift))|(ink<<shift);
        }
        x+=advance;
    }
}

static const char *condition(int code) {
    if (code<=1) return "晴";
    if (code<=3) return "曇";
    if (code<=48) return "霧";
    if (code>=95) return "雷";
    if ((code>=71 && code<=77) || code==85 || code==86) return "雪";
    return "雨";
}

void weather_view(uint8_t *frame,const feeds_t *f,const terminal_t *ui,int day,int hour) {
    bool home=ui->view==HOME;
    int ink=ui->dark?1:0;
    memset(frame,0,4000);
    memset(frame+4000,ui->dark?0:0x55,home?14000:26000);
    label(frame,108,19,2,"Open-Meteo");
    label(frame,360,19,1,"天気");
    if (home) {
        memset(frame+18000,0xaa,8000);
        int shown=0;
        for(int i=0;i<3 && shown<2;i++){
            const series_t *q=f->quotes+i;
            if(!(market_mask() & f->valid & (2u<<i)) || q->n<2)continue;
            char value[40];
            unsigned v=q->price[q->n-1];
            if(i==2)snprintf(value,sizeof value,"%u.%02u",v/100,v%100);
            else snprintf(value,sizeof value,"%u 円",v);
            int x=100+200*shown++;
            label(frame,x,199,0,i==0?"世界株式":i==1?"金":"USD/JPY");
            label(frame,x,237,0,value);
        }
        if(!shown)label(frame,200,217,0,market_mask()?"相場 データなし":"相場 未設定");
    }
    const forecast_t *w=NULL;
    if (f->valid&1) for (int i=0;i<2;i++)
        if (f->days[i].day==day+(hour>=18)) w=&f->days[i];
    if (!w) {
        int s=weather_status();
        label(frame,200,88,ink,s==UNSET?"Wi-Fi 未設定":s==WIFI_ERROR?"Wi-Fi 接続失敗":
              s==CLOCK_ERROR?"時刻 未設定":"天気 取得失敗");
        label(frame,200,137,ink,"USBで設定");
        return;
    }
    char text[80];
    snprintf(text,sizeof text,"%s  %s   降水 %d%%",hour>=18?"明日":"今日",condition(w->code),w->rain);
    label(frame,200,83,ink,text);
    snprintf(text,sizeof text,"最高 %d℃    最低 %d℃",w->hi,w->lo);
    label(frame,200,136,ink,text);
    if (home) return;
    for (int i=0;i<3;i++) {
        int h=6+6*i, x=67+133*i;
        snprintf(text,sizeof text,"%02d:00",h);
        label(frame,x,192,ink,text);
        snprintf(text,sizeof text,"%d℃",w->temp[h]);
        label(frame,x,230,ink,text);
        snprintf(text,sizeof text,"%d%%",w->prob[h]);
        label(frame,x,268,ink,text);
    }
}

static void point(uint8_t *frame,int x,int y,unsigned color){
    if((unsigned)x>=400 || (unsigned)y>=300)return;
    unsigned shift=6-2*(x%4);
    uint8_t *p=frame+100*y+x/4;
    *p=(*p&~(3u<<shift))|(color<<shift);
}
void market_view(uint8_t *frame,const feeds_t *f,const terminal_t *ui,int day){
    unsigned k=ui->view-EQUITY;
    const series_t *q=f->quotes+k;
    int ink=ui->dark?1:0;
    memset(frame,ui->dark?0:0x55,FRAME_BYTES);
    memset(frame,0,4000);
    label(frame,116,19,2,k==0?"世界株式 投信":k==1?"金 投信":"USD/JPY");
    label(frame,342,19,1,((const char*[]){"1週間","1月","半年","1日"})[ui->period]);
    if(!(market_mask()&(2u<<k)) || !(f->valid&(2u<<k)) || q->n<2 || q->n>POINTS){
        label(frame,200,132,ink,market_mask()&(2u<<k)?"取得失敗":"相場 未設定");
        label(frame,200,179,ink,"USBで設定");
        return;
    }
    int end=q->n-1,first=end-1;
    int span=((int[]){7,30,183,1})[ui->period];
    while(first>0 && q->day[end]-q->day[first-1]<=span)first--;
    uint32_t lo=q->price[end],hi=lo;
    for(int i=first;i<=end;i++){
        if(q->price[i]<lo)lo=q->price[i];
        if(q->price[i]>hi)hi=q->price[i];
    }
    int prev=0;
    for(int x=0;x<=350;x++){
        int index=first+x*(end-first)/350;
        int frac=x*(end-first)%350;
        int v=(int)q->price[index];
        if(index<end)v+=((int)q->price[index+1]-v)*frac/350;
        int y=hi==lo?171:230-(v-(int)lo)*118/(int)(hi-lo);
        if(!x)prev=y;
        for(int h=prev;h!=y;h+=h<y?1:-1)point(frame,x+25,h,3);
        point(frame,x+25,y,3);point(frame,x+25,y+1,3);
        prev=y;
    }
    char value[70];
    unsigned v=q->price[end];
    int delta=(int)v-(int)q->price[end-1];
    if(k==2)snprintf(value,sizeof value,"%u.%02u 円  %+.2f",v/100,v%100,delta/100.0);
    else snprintf(value,sizeof value,"%u 円  %+d",v,delta);
    label(frame,200,73,ink,value);
    snprintf(value,sizeof value,"%d日前  /  長押し 期間変更",day-q->day[end]);
    label(frame,200,273,ink,value);
}
