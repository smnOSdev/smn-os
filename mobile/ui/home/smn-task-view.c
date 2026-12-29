#include "smn-task-view.h"
#include "smn-home.h"
#include "smn-font.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

typedef struct { int x,y,w,h; } Rect;
typedef struct { int app;Rect outer,close,preview; } Card;
static SMNFont regular,bold;
static int min(int a,int b){return a<b?a:b;}
static int max(int a,int b){return a>b?a:b;}
static int unit(int w,int h,int n){return max(1,n*min(w,h*536/960)/536);}
static int inside(Rect r,int x,int y)
{return x>=r.x && y>=r.y && x<r.x+r.w && y<r.y+r.h;}
static void text(SMNGfx *g,const char *str,int x,int y,int px,int weight,uint32_t color)
{
    SMNFont *font=weight && bold.info?&bold:&regular;
    (void)smn_font_draw(g,font,str,x,y,px,color,255);
}
static void center(SMNGfx *g,const char *str,int x,int y,int px,int weight,uint32_t color)
{
    SMNFont *font=weight && bold.info?&bold:&regular;
    text(g,str,x-smn_font_width(font,str,px)/2,y,px,weight,color);
}
static int fonts(void)
{
    if(!regular.info && smn_font_load(&regular,"/usr/share/smn/Manrope_400Regular.ttf")<0 &&
       smn_font_load(&regular,"fonts/Manrope_400Regular.ttf")<0 &&
       smn_font_load(&regular,"fonts/DejaVuSans.ttf")<0)return -1;
    if(!bold.info && smn_font_load(&bold,"/usr/share/smn/Manrope_700Bold.ttf")<0 &&
       smn_font_load(&bold,"fonts/Manrope_700Bold.ttf")<0)
        (void)smn_font_load(&bold,"fonts/DejaVuSans-Bold.ttf");
    return 0;
}
static uint32_t dim(uint32_t c,unsigned a)
{
    unsigned r=((c>>16)&255U)*a/255U,gg=((c>>8)&255U)*a/255U,b=(c&255U)*a/255U;
    return r<<16|gg<<8|b;
}
static int backdrop(SMNGfx *g,const SMNSettingsState *s)
{
    if(!g || !g->canvas || g->width<240 || g->height<320 || g->width>4096 || g->height>4096 || fonts()<0)return -1;
    smn_gfx_reset_clip(g);
    const uint32_t *wall=smn_home_wallpaper(g);
    if(wall && !s->reduce_transparency){
        size_t n=(size_t)g->width*(size_t)g->height;
        for(size_t i=0;i<n;i++)g->canvas[i]=dim(wall[i],115);
    }else smn_gfx_clear(g,0x0B101C);
    smn_home_draw_status(g,time(NULL));
    int w=g->width,h=g->height;
    smn_gfx_rounded_rect(g,w/2-unit(w,h,38),h-unit(w,h,28),unit(w,h,76),
                         unit(w,h,4),unit(w,h,2),0xECF2FF,255);
    return 0;
}
static int cards(const SMNTaskManager *t,int w,int h,Card out[SMN_TASK_CAPACITY])
{
    int ids[SMN_TASK_CAPACITY],count=0;
    for(int i=1;i<=SMN_TASK_CAPACITY;i++)
        if(smn_app_alive(smn_task_peek(t,i)))ids[count++]=i;
    if(count==2 && smn_task_peek(t,ids[1])->last_used>smn_task_peek(t,ids[0])->last_used){
        int temp=ids[0];ids[0]=ids[1];ids[1]=temp;
    }
    int gap=unit(w,h,16),m=unit(w,h,25),pad=unit(w,h,10);
    int cw=min((w-2*m-gap)/2,h*44/100);
    int title=unit(w,h,64),ch=min(h*64/100,
        title+2*pad+(cw-2*pad)*h/w+unit(w,h,16));
    int x=(w-count*cw-(count-1)*gap)/2,y=h*23/100;
    for(int i=0;i<count;i++){
        Rect outer={x+i*(cw+gap),y,cw,ch};
        int close=unit(w,h,36);
        Rect thumb={outer.x+pad,outer.y+title,cw-2*pad,ch-title-pad};
        out[i]=(Card){ids[i],outer,{outer.x+cw-close-pad,outer.y+pad,close,close},thumb};
    }
    return count;
}
static void preview(SMNGfx *g,Rect r,const SMNAppManager *app,int radius)
{
    smn_gfx_rounded_rect(g,r.x,r.y,r.w,r.h,radius,0x0A1427,255);
    if(!app->frame_valid || !app->snapshot){
        center(g,"Opening...",r.x+r.w/2,r.y+r.h/2,unit(g->width,g->height,17),0,0xAABAD1);
        return;
    }
    /* Aspect-preserving snapshot, clipped to the rounded phone preview. */
    int dw=r.w,dh=(int)((long)dw*app->height/app->width);
    if(dh>r.h){dh=r.h;dw=(int)((long)dh*app->width/app->height);}
    int ox=r.x+(r.w-dw)/2,oy=r.y+(r.h-dh)/2;
    for(int y=0;y<dh;y++)for(int x=0;x<dw;x++){
        int px=ox+x-r.x,py=oy+y-r.y;
        int cx=px<radius?radius-px-1:px>=r.w-radius?px-(r.w-radius):0;
        int cy=py<radius?radius-py-1:py>=r.h-radius?py-(r.h-radius):0;
        if(cx*cx+cy*cy>radius*radius)continue;
        /* Average the covered source pixels instead of dropping samples;
           thin font strokes and icon edges remain legible when reduced. */
        int sx0=x*app->width/dw,sx1=max(sx0+1,(x+1)*app->width/dw);
        int sy0=y*app->height/dh,sy1=max(sy0+1,(y+1)*app->height/dh);
        unsigned red=0,green=0,blue=0,count=0;
        for(int sy=sy0;sy<sy1;sy++)for(int sx=sx0;sx<sx1;sx++){
            uint32_t c=app->snapshot[(size_t)sy*(size_t)app->width+(size_t)sx];
            red+=(c>>16)&255U;green+=(c>>8)&255U;blue+=c&255U;count++;
        }
        g->canvas[(size_t)(oy+y)*(size_t)g->width+(size_t)(ox+x)]=
            (red/count)<<16 | (green/count)<<8 | blue/count;
    }
    smn_gfx_rounded_rect_outline(g,r.x,r.y,r.w,r.h,radius,1,0x8D9DBB,110);
}
int smn_task_view_render(SMNGfx *g,const SMNTaskManager *tasks,const SMNSettingsState *s)
{
    if(!tasks || !s || backdrop(g,s)<0)return -1;
    int w=g->width,h=g->height;
    text(g,"Recent apps",unit(w,h,28),h*9/100,unit(w,h,43),1,0xF4F7FF);
    Card list[SMN_TASK_CAPACITY];int n=cards(tasks,w,h,list);
    if(!n){
        center(g,"No recent apps",w/2,h*47/100,unit(w,h,29),1,0xDDE6F8);
        center(g,"Open an app to see it here",w/2,h*53/100,unit(w,h,19),0,0x97A9C4);
    }
    for(int i=0;i<n;i++){
        Card c=list[i];Rect r=c.outer,k=c.close;
        const SMNAppManager *app=smn_task_peek(tasks,c.app);
        int rad=unit(w,h,23);
        smn_home_draw_surface(g,r.x,r.y,r.w,r.h,rad,s->reduce_transparency,s->high_contrast,0);
        int px=unit(w,h,22);
        int tx=r.x+unit(w,h,15),ty=r.y+unit(w,h,13);
        text(g,smn_app_name(c.app),tx,ty,px,1,0xF0F6FF);
        text(g,app->pending?(app->frame_valid?"Working":"Opening"):"Ready",
             tx,ty+unit(w,h,29),unit(w,h,15),0,0xAAB9D0);
        preview(g,c.preview,app,unit(w,h,17));
        smn_gfx_rounded_rect(g,k.x,k.y,k.w,k.h,k.w/2,0x7284A4,80);
        int d=k.w/4,xx=k.x+k.w/2,yy=k.y+k.h/2;
        smn_gfx_line(g,xx-d,yy-d,xx+d,yy+d,0xF4F8FF,240);
        smn_gfx_line(g,xx+d,yy-d,xx-d,yy+d,0xF4F8FF,240);
    }
    if(n)center(g,"Tap a card to resume",w/2,h*90/100,unit(w,h,18),0,0xB9C6DC);
    return 0;
}
int smn_task_view_hit(const SMNTaskManager *tasks,int w,int h,int x,int y)
{
    if(!tasks || w<240 || h<320 || w>4096 || h>4096 || x<0 || y<0 || x>=w || y>=h)return 0;
    if(y>=h-unit(w,h,46))return SMN_TASK_VIEW_HOME;
    Card list[SMN_TASK_CAPACITY];int n=cards(tasks,w,h,list);
    for(int i=0;i<n;i++){
        if(inside(list[i].close,x,y))return -list[i].app;
        if(inside(list[i].outer,x,y))return list[i].app;
    }
    return 0;
}
int smn_task_loading_render(SMNGfx *g,int app,const SMNSettingsState *s)
{
    if(backdrop(g,s)<0)return -1;
    int w=g->width,h=g->height;
    center(g,smn_app_name(app),w/2,h*43/100,unit(w,h,48),1,0xEEF4FF);
    center(g,"Opening...",w/2,h*51/100,unit(w,h,23),0,0x9FB2D1);
    return 0;
}
void smn_task_view_destroy(void){smn_font_destroy(&regular);smn_font_destroy(&bold);}
