#include "smn-motion.h"

#include <stdlib.h>
#include <string.h>
#if defined(__aarch64__) && defined(__ARM_NEON)
#include <arm_neon.h>
#endif

void smn_motion_destroy(SMNMotionPlan *p)
{
    if(!p)return;
    free(p->spans);
    *p=(SMNMotionPlan){0};
}

int smn_motion_plan(SMNMotionPlan *p,const uint32_t *from,
                    const uint32_t *to,int w,int h)
{
    if(!p || !from || !to || w<=0 || h<=0 ||
       (size_t)w>SIZE_MAX/(size_t)h/sizeof(uint32_t))return -1;
    smn_motion_destroy(p);
    p->spans=malloc((size_t)h*sizeof(*p->spans));
    if(!p->spans)return -1;
    p->width=w;p->height=h;p->top=h;p->bottom=0;
    for(int y=0;y<h;y++){
        size_t i=(size_t)y*(size_t)w;
        const uint32_t *a=from+i,*b=to+i;
        if(!memcmp(a,b,(size_t)w*4U))continue;
        int left=0,right=w;
        while(right-left>=32 && !memcmp(a+left,b+left,128))left+=32;
        while(right-left>=32 && !memcmp(a+right-32,b+right-32,128))right-=32;
        if(right<=left)continue;
        p->spans[p->count++]=(SMNMotionSpan){y,left,right};
        if(p->top>y)p->top=y;
        p->bottom=y+1;
    }
    return 0;
}

/* Cubic smoothstep, exactly 0 and 256 at the endpoints. */
static unsigned ease(unsigned p)
{
    if(p>=256)return 256;
    return (p*p*(768U-2U*p)+32768U)>>16;
}

static uint32_t weighted(uint32_t a,uint32_t b,uint32_t wall,
                         unsigned wa,unsigned wb,unsigned ww)
{
    if(a==b)return a;
    uint32_t rb=((a&0xFF00FFU)*wa+(b&0xFF00FFU)*wb+
                 (wall&0xFF00FFU)*ww)>>8;
    uint32_t green=((a&0x00FF00U)*wa+(b&0x00FF00U)*wb+
                    (wall&0x00FF00U)*ww)>>8;
    return (rb&0xFF00FFU)|(green&0x00FF00U);
}

void smn_motion_compose(const SMNMotionPlan *p,uint32_t *dst,
                        const uint32_t *from,const uint32_t *to,
                        const uint32_t *wall,unsigned progress)
{
    if(!p || !p->spans || !dst || !from || !to)return;
    if(progress>256)progress=256;
    unsigned wa,wb,ww;
    if(wall){
        /* Stagger the two whole layers. The departing content fades
         * first, the arriving content fades in without a black flash.
         * Common pixels remain exactly stationary, including the dock. */
        unsigned out=ease(progress*256U/144U);
        unsigned in=ease(progress<=112?0:(progress-112)*256U/144U);
        wa=256-out;wb=in;ww=out-in;
    }else{
        wb=ease(progress);wa=256-wb;ww=0;
    }
    for(int k=0;k<p->count;k++){
        const SMNMotionSpan *s=&p->spans[k];
        size_t offset=(size_t)s->y*(size_t)p->width+(size_t)s->left;
        size_t count=(size_t)(s->right-s->left),i=0;
        const uint32_t *a=from+offset,*b=to+offset,*bg=wall?wall+offset:a;
        uint32_t *out=dst+offset;
        if(progress==0 || progress==256 || wa==256 || wb==256){
            memcpy(out,wb==256?b:a,count*4U);
            continue;
        }
#if defined(__aarch64__) && defined(__ARM_NEON)
        /* 4 native XRGB8888 pixels in one vector; weights add to 256.
           Keep equal source/destination pixels unchanged during a staged
           fade, even when the underlying wallpaper differs. */
        uint8x8_t av=vdup_n_u8((uint8_t)wa);
        uint8x8_t bv=vdup_n_u8((uint8_t)wb);
        uint8x8_t cv=vdup_n_u8((uint8_t)ww);
        for(;count-i>=4;i+=4){
            uint32x4_t x=vld1q_u32(a+i),y=vld1q_u32(b+i);
            uint8x16_t xx=vreinterpretq_u8_u32(x),yy=vreinterpretq_u8_u32(y);
            uint16x8_t lo=vmull_u8(vget_low_u8(xx),av);
            uint16x8_t hi=vmull_u8(vget_high_u8(xx),av);
            lo=vmlal_u8(lo,vget_low_u8(yy),bv);
            hi=vmlal_u8(hi,vget_high_u8(yy),bv);
            if(ww){
                uint8x16_t zz=vreinterpretq_u8_u32(vld1q_u32(bg+i));
                lo=vmlal_u8(lo,vget_low_u8(zz),cv);
                hi=vmlal_u8(hi,vget_high_u8(zz),cv);
            }
            uint32x4_t value=vreinterpretq_u32_u8(vcombine_u8(vshrn_n_u16(lo,8),vshrn_n_u16(hi,8)));
            if(ww)value=vbslq_u32(vceqq_u32(x,y),x,value);
            vst1q_u32(out+i,value);
        }
#endif
        for(;i<count;i++)out[i]=weighted(a[i],b[i],bg[i],wa,wb,ww);
    }
}
