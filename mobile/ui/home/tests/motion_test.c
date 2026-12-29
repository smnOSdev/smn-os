#include "smn-motion.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    enum { W=97,H=9,N=W*H };
    uint32_t a[N],b[N],wall[N],dst[N];
    for(int i=0;i<N;i++){
        a[i]=0x112233;b[i]=0x112233;wall[i]=0x02060b;
    }
    /* Two distant separated elements: both must fade on the same frame. */
    a[W+35]=0xE0C0A0;b[W+35]=0x202020;
    a[7*W+75]=0xA0C0E0;b[7*W+75]=0x303030;
    SMNMotionPlan p={0};
    assert(smn_motion_plan(&p,a,b,W,H)==0);
    assert(p.count==2 && p.top==1 && p.bottom==8);
    memcpy(dst,a,sizeof(dst));
    smn_motion_compose(&p,dst,a,b,NULL,128);
    assert(dst[W+35]==0x807060 && dst[7*W+75]==0x687888);
    for(int i=0;i<N;i++)if(a[i]==b[i])assert(dst[i]==a[i]);
    smn_motion_compose(&p,dst,a,b,wall,128);
    assert(dst[W+35]!=a[W+35] && dst[W+35]!=b[W+35]);
    /* Midpoint primarily shows backdrop, not two overlapping labels. */
    assert((dst[W+35]>>16)<24U);
    assert(dst[7*W+75]!=a[7*W+75] && dst[7*W+75]!=b[7*W+75]);
    for(int i=0;i<N;i++)if(a[i]==b[i])assert(dst[i]==a[i]);
    for(unsigned t=0;t<=256;t++){
        smn_motion_compose(&p,dst,a,b,wall,t);
        if(t==0)assert(!memcmp(dst,a,sizeof(dst)));
        if(t==256)assert(!memcmp(dst,b,sizeof(dst)));
        for(int i=0;i<N;i++)if(a[i]==b[i])assert(dst[i]==a[i]);
    }
    smn_motion_destroy(&p);
    assert(!p.spans);
    puts("SMN MOTION: whole-layer ease, stationary shared pixels, exact endpoints OK");
    return 0;
}
