#ifndef SMN_MOTION_H
#define SMN_MOTION_H
#include <stddef.h>
#include <stdint.h>

typedef struct { int y, left, right; } SMNMotionSpan;
typedef struct {
    SMNMotionSpan *spans;
    int width,height,count,top,bottom;
} SMNMotionPlan;

int smn_motion_plan(SMNMotionPlan *plan,const uint32_t *from,
                    const uint32_t *to,int width,int height);
void smn_motion_destroy(SMNMotionPlan *plan);
/* Compose complete, uncut layers. The optional wallpaper supplies the
   stationary background for page and lock transitions. */
void smn_motion_compose(const SMNMotionPlan *plan,uint32_t *canvas,
                        const uint32_t *from,const uint32_t *to,
                        const uint32_t *wallpaper,unsigned progress);
#endif
