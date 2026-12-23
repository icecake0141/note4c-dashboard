#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

enum { BACH, CANON, MOONLIGHT, WATER_PIECES };
// Streaming mono PCM. One block is 10 ms at 16 kHz.
enum {
    WATER_BLOCK=160, WATER_MINUTES=5, WATER_BLOCK_MS=10,
    WATER_PER_MINUTE=60000/WATER_BLOCK_MS,
    WATER_BLOCKS=WATER_MINUTES*WATER_PER_MINUTE,
    WATER_DURATION_MS=WATER_BLOCKS*WATER_BLOCK_MS,
    WATER_FADE=30, WATER_DEFAULT=3, WATER_MAX=6
};
static inline unsigned water_marks(unsigned played){
    return played>=WATER_BLOCKS?0:WATER_MINUTES-played/WATER_PER_MINUTE;
}
typedef struct {
    float a,b,y,z,splash,decay;
    unsigned wait;
} raindrop_t;
typedef struct {
    float a,b,y,z,glide;
    unsigned left;
} brook_t;
typedef struct {
    uint32_t seed;
    raindrop_t drops[6];
    brook_t ripples[5];
    brook_t bubbles[4];
    float flow,plunge,depth;
    float pink_rows[9],pink_sum,rumble,current,bank;
    unsigned tick;
    float low,mid,high,swell,gain,surge;
    float bass,air,jet1,jet2,jet3,foam;
    int block;
} water_t;

static inline float water_random(water_t *w){
    uint32_t x=w->seed;
    x^=x<<13;x^=x>>17;x^=x<<5;
    w->seed=x;
    return (float)(x>>8)*(1.f/8388608.f)-1.f;
}

// Voss-McCartney octave layers plus a white top octave. Remove sub-bass drift.
static inline float pink_sample(water_t *w){
    unsigned tick=++w->tick & 511u;
    if(tick){
        unsigned row=__builtin_ctz(tick);
        float x=water_random(w);
        w->pink_sum+=x-w->pink_rows[row];
        w->pink_rows[row]=x;
    }
    float pink=(w->pink_sum+water_random(w))*.1f;
    w->rumble+=.016f*(pink-w->rumble);
    return pink-w->rumble;
}
static inline float brook_sample(water_t *w){
    float x=water_random(w);
    w->current+=.24f*(x-w->current);
    w->bank+=.055f*(x-w->bank);
    float value=.66f*(w->current-w->bank);
    for(int i=0;i<5;i++){
        brook_t *r=w->ripples+i;
        if(!r->left){
            float u=.5f+.5f*water_random(w);
            float angle=(370.f+1500.f*u*u)*(6.2831853f/16000.f);
            float decay=.996f-.006f*u;
            r->a=2.f*decay*cosf(angle);
            r->b=decay*decay;
            r->glide=(2.f-r->a)*.00034f;
            r->z=(.17f+.15f*u)*sinf(angle)*water_random(w);
            r->y=0;
            r->left=560+(unsigned)(640.f*(1.f+water_random(w)));
        }
        float y=r->a*r->y-r->b*r->z;
        r->a-=r->glide;r->z=r->y;r->y=y;r->left--;
        value+=y;
    }
    return value*(1.f-.7f*w->surge);
}
// A continuous stream entrains air at the surface. Larger bubbles ring
// lower and longer, with a slight upward pitch sweep as they detach.
static inline float pour_sample(water_t *w){
    float jet=water_random(w);
    w->plunge+=.38f*(jet-w->plunge);
    w->depth+=.095f*(jet-w->depth);
    float splash=.49f*(w->plunge-w->depth);
    for(int i=0;i<4;i++){
        brook_t *r=w->bubbles+i;
        if(!r->left){
            float u=.5f+.5f*water_random(w);
            float angle=(260.f+1280.f*u*u)*(6.2831853f/16000.f);
            float d=.991f-.012f*u;
            r->a=2.f*d*cosf(angle);
            r->b=d*d;
            r->glide=(2.f*d-r->a)*.0014f;
            r->y=0;
            r->z=(.12f+.13f*u)*sinf(angle)*water_random(w);
            r->left=180+(unsigned)(165.f*(1.f+water_random(w)));
        }
        float y=r->a*r->y-r->b*r->z;
        r->a-=r->glide;r->z=r->y;r->y=y;r->left--;
        splash+=y;
    }
    return splash*(.95f+w->flow);
}
static inline void water_render(water_t *w,int16_t *pcm,int level,bool stop){
    // Smooth volume steps and finish on an exact zero, even on manual stop.
    static const float gain[]={0,.24f,.34f,.48f,.62f,.79f,1.f};
    if(stop && w->block<WATER_BLOCKS-WATER_FADE)w->block=WATER_BLOCKS-WATER_FADE;
    int left=WATER_BLOCKS-1-w->block;
    float fade=left<WATER_FADE?(float)left/WATER_FADE:1.f;
    float target=gain[level]*fade;
    float step=(target-w->gain)/(w->block<35?1600.f:320.f);
    if(left<WATER_FADE)step=(target-w->gain)/WATER_BLOCK;
    w->swell+=.055f*(water_random(w)-w->swell);
    w->surge+=.025f*(w->swell-w->surge);
    w->flow+=.018f*(3.5f*w->swell-w->flow);
    w->flow=fminf(.42f,fmaxf(-.45f,w->flow));
    for(int i=0;i<WATER_BLOCK;i++){
        float x=water_random(w);
        // Distant rain plus short, independently timed impacts on nearby surfaces.
        w->low+=.022f*(x-w->low);
        w->mid+=.18f*(x-w->mid);
        w->high+=.65f*(x-w->high);
        float bed=.76f*(w->mid-w->low)+.24f*(w->high-w->mid);
        float hits=0,spray=0;
        for(int j=0;j<6;j++){
            raindrop_t *r=w->drops+j;
            if(!r->wait){
                bool near=j<2;
                float u=.5f*(1.f+water_random(w));
                float hz=near?580.f+1250.f*u:2900.f+3200.f*u;
                float decay=near?.972f:.921f;
                float strength=.5f+.5f*water_random(w);
                float size=(near?.13f:.036f)+(near?.42f:.19f)*strength*strength;
                float theta=hz*(6.2831853f/16000.f);
                r->a=2.f*decay*cosf(theta);
                r->b=decay*decay;
                r->y=0;r->z=-size*sinf(theta);
                r->splash=size*1.15f;
                r->decay=near?.988f:.975f;
                r->wait=150+(unsigned)((near?1510.f:220.f)*(1.f+water_random(w)));
            }
            r->wait--;
            if(r->splash<.0001f)continue;
            float y=r->a*r->y-r->b*r->z;
            r->z=r->y;r->y=y;
            hits+=y;spray+=r->splash;r->splash*=r->decay;
        }
        float rain=bed*(1.04f+.85f*w->surge)+(.72f*hits+.70f*spray*(x-w->mid))*(.95f+.40f*w->swell);
        float brook=brook_sample(w);
        float pink=pink_sample(w);
        // A continuous spray under the individual drops. Its fluctuations are
        // independent of the piano so that quiet phrases keep the same cover.
        float sample=1.10f*rain+1.29f*brook+.62f*pink;
        w->bass+=.065f*(sample-w->bass);
        sample-=w->bass;
        w->air+=.76f*(sample-w->air);
        float jet=water_random(w);
        w->foam+=.004f*(water_random(w)-w->foam);
        // Short FIR with zeros at DC and Nyquist, strongest around 4.7 kHz.
        float mist=(jet-w->jet2)-.36f*(w->jet1-w->jet3);
        w->jet3=w->jet2;w->jet2=w->jet1;w->jet1=jet;
        float pressure=1.f+.14f*w->swell+1.2f*w->foam;
        sample=.76f*w->air+.205f*mist*pressure+.27f*hits+pour_sample(w);
        w->gain+=step;
        float v=sample*w->gain;
        // Leave ordinary levels linear. Round off only large splash peaks.
        float excess=fabsf(v)-.70f;
        if(excess>0)v=copysignf(.70f+.40f*excess/(.40f+excess),v);
        pcm[i]=(int16_t)(28000.f*v);
    }
    if(!left)pcm[WATER_BLOCK-1]=0;
    w->block++;
}

typedef struct {unsigned raw,ticks;bool armed;} water_keys_t;
// Ignore the initiating hold, chords and repeated samples of the same press.
static inline bool water_keys(water_keys_t *keys,unsigned mask,int *level){
    if(mask!=keys->raw){keys->raw=mask;keys->ticks=0;}
    if(mask&(mask-1))keys->armed=false;
    if(keys->ticks<4){keys->ticks++;return false;}
    if(!mask){keys->armed=true;return false;}
    if(!keys->armed)return false;
    keys->armed=false;
    if(mask==2 && *level<WATER_MAX)(*level)++;
    if(mask==4 && *level>1)(*level)--;
    return mask==1;
}
