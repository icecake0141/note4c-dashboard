#include "datetime_ui.h"
#include "glyphs.h"
#include <string.h>

enum { BLACK, WHITE, YELLOW, RED };
static void rect(uint8_t *f,int x,int y,int w,int h,unsigned color) {
    for (int row=y;row<y+h;row++) for (int col=x;col<x+w;col++) {
        if ((unsigned)row>=300 || (unsigned)col>=400) continue;
        unsigned shift=6-2*(col%4);
        uint8_t *p=&f[100*row+col/4];
        *p=(*p&~(3u<<shift))|(color<<shift);
    }
}
static void glyph(uint8_t *f,int x,int y,int id,int color) {
    for(int i=0;i<32;i++) for(int j=0;j<32;j++)
        if(glyphs[id][i]&(1u<<j)) rect(f,x+j-16,y+i,1,1,color);
}
static void pair(uint8_t *f,int x,int y,int n,int color) {
    glyph(f,x-7,y,n/10,color);
    glyph(f,x+7,y,n%10,color);
}
static int days(int year,int month) {
    const int lengths[]={31,28,31,30,31,30,31,31,30,31,30,31};
    return lengths[month-1]+(month==2 && year%4==0 && (year%100!=0 || year%400==0));
}
static int weekday(int y,int m,int d) {
    const int offset[]={0,3,2,5,0,3,5,1,4,6,2,4};
    if(m<3) y--;
    return (y+y/4-y/100+y/400+offset[m-1]+d)%7;
}
static void digit(uint8_t *f,int x,int n,int ink) {
    static const unsigned segments[]={63,6,91,79,102,109,125,7,127,111};
    static const int bars[][4]={
        {8,0,50,10},{56,7,10,49},{56,62,10,49},{8,108,50,10},
        {0,62,10,49},{0,7,10,49},{8,54,50,10}};
    for(int i=0;i<7;i++) if(segments[n]&(1u<<i))
        rect(f,x+bars[i][0],87+bars[i][1],bars[i][2],bars[i][3],ink);
}
bool draw_datetime(uint8_t *f,civil_time_t t,bool calendar,int offset,bool dark) {
    int ink=dark?(calendar?WHITE:YELLOW):BLACK;
    memset(f,dark?0:(calendar?0x55:0xaa),30000);
    if(t.year<1970 || t.year>9999 || t.month<1 || t.month>12 ||
       t.day<1 || t.day>days(t.year,t.month) || t.hour<0 || t.hour>=24 ||
       t.minute<0 || t.minute>=60 || offset < -1200 || offset>1200) {
        for(int i=0;i<5;i++) glyph(f,148+i*26,134,19+i,ink);
        return false;
    }
    int dow=weekday(t.year,t.month,t.day);
    if(!calendar) {
        pair(f,133,19,t.month,ink); glyph(f,163,19,11,ink);
        pair(f,193,19,t.day,ink); glyph(f,221,19,10,ink);
        glyph(f,259,19,10+dow,ink); glyph(f,283,19,18,ink);
        rect(f,21,61,358,3,ink);
        digit(f,31,t.hour/10,ink); digit(f,112,t.hour%10,ink);
        digit(f,222,t.minute/10,ink); digit(f,303,t.minute%10,ink);
        rect(f,194,116,12,12,ink);rect(f,194,165,12,12,ink);
        rect(f,21,228,358,3,ink);
        pair(f,185,249,t.year/100,ink);pair(f,213,249,t.year%100,ink);
        return true;
    }
    int index=t.year*12+t.month-1+offset;
    int y=index/12,m=index%12+1;
    if(y>9999) return false;
    rect(f,0,0,400,46,BLACK);
    pair(f,28,8,y/100,WHITE);pair(f,56,8,y%100,WHITE);glyph(f,84,8,17,WHITE);
    pair(f,119,8,m,YELLOW);glyph(f,149,8,11,YELLOW);
    glyph(f,312,8,10+dow,YELLOW);glyph(f,337,8,18,YELLOW);glyph(f,362,8,10,YELLOW);
    for(int i=0;i<7;i++) {
        if(i==6) rect(f,336,50,52,31,YELLOW);
        glyph(f,38+54*i,50,10+i,i==0?RED:i==6?BLACK:ink);
    }
    rect(f,11,84,378,2,ink);
    int first=weekday(y,m,1),count=days(y,m);
    int step=first+count>35?34:40;
    for(int d=1;d<=count;d++){
        int slot=first+d-1,x=38+54*(slot%7),top=90+step*(slot/7);
        int color=slot%7?ink:RED;
        if(offset==0 && d==t.day){rect(f,x-22,top,44,32,RED);color=WHITE;}
        if(d<10) glyph(f,x,top,d,color); else pair(f,x,top,d,color);
    }
    return true;
}
