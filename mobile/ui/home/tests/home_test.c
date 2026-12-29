#include "smn-home.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

static void click(int w,int h,SMNHomeView view,float x,float y,int expected)
{
    float s=fminf((float)w/484.0f,(float)h/874.0f);
    int ox=(w-(int)lroundf(484*s))/2;
    int xx=ox+(int)lroundf(x*s);
    int yy=y<0?h+(int)lroundf(y*s):(int)lroundf(y*s);
    int got=smn_home_hit_test_view(w,h,xx,yy,view);
    if(got!=expected){
        fprintf(stderr,"Hit test %dx%d view %d (%d,%d): got %d, want %d\n",
                w,h,view,xx,yy,got,expected);
        abort();
    }
}

static int control_tap(SMNSettingsState *state,int w,int h,float x,float y)
{
    float s=fminf((float)w/484.0f,(float)h/874.0f);
    int ox=(w-(int)lroundf(484*s))/2;
    return smn_control_handle_tap(state,w,h,ox+(int)lroundf(x*s),
                                 y<0?h+(int)lroundf(y*s):(int)lroundf(y*s));
}

static void check_size(int w,int h)
{
    size_t count=(size_t)w*(size_t)h;
    uint32_t *canvas=calloc(count,sizeof(*canvas));
    assert(canvas);
    SMNGfx g={0};
    g.width=w;g.height=h;g.canvas=canvas;g.fd=-1;
    for(int v=SMN_HOME_PERSONAL;v<=SMN_HOME_MEDIA;v++){
        assert(smn_home_render_view(&g,(SMNHomeView)v,0,0)==0);
        assert(canvas[count/2]!=0);
        assert(smn_home_render_view(&g,(SMNHomeView)v,1,1)==0);
    }
    /* Glass-off must hide the previous page completely outside the modal.
       Glass-on retains a smooth, shared backdrop for the two folders. */
    int row=(int)lroundf(200.0f*fminf((float)w/484.0f,(float)h/874.0f));
    uint32_t *back=malloc((size_t)w*sizeof(*back));
    assert(back);
    assert(smn_home_render_view(&g,SMN_HOME_MEDIA,0,0)==0);
    memcpy(back,canvas+(size_t)row*(size_t)w,(size_t)w*sizeof(*back));
    assert(smn_home_render_view(&g,SMN_HOME_EVERYDAY,0,0)==0);
    assert(!memcmp(back,canvas+(size_t)row*(size_t)w,(size_t)w*sizeof(*back)));
    int different=0;
    for(int x=0;x<w;x++)if(back[x]!=back[0])different=1;
    assert(different);
    assert(smn_home_render_view(&g,SMN_HOME_MEDIA,1,0)==0);
    const uint32_t *wall=smn_home_wallpaper(&g);
    assert(wall);
    for(int x=0;x<w;x++){
        size_t i=(size_t)row*(size_t)w+(size_t)x;
        uint32_t expected=0;
        for(unsigned shift=0;shift<=16;shift+=8){
            unsigned a=(wall[i]>>shift)&255U,b=(0x080D19U>>shift)&255U;
            expected|=((a*151U+b*104U+127U)/255U)<<shift;
        }
        assert(canvas[i]==expected);
    }
    /* Compare two empty points in the opaque panel: its interior is flat,
       independent of wallpaper and position. */
    float scale=fminf((float)w/484.0f,(float)h/874.0f);
    int ox=(w-(int)lroundf(484.0f*scale))/2;
    size_t x=(size_t)(ox+(int)lroundf(55.0f*scale));
    size_t y1=(size_t)(h-(int)lroundf(395.0f*scale));
    size_t y2=(size_t)(h-(int)lroundf(143.0f*scale));
    assert(canvas[y1*(size_t)w+x]==0x202A3BU);
    assert(canvas[y2*(size_t)w+x]==0x202A3BU);
    assert(smn_home_render_view(&g,SMN_HOME_MEDIA,0,0)==0);
    assert(!memcmp(back,canvas+(size_t)row*(size_t)w,(size_t)w*sizeof(*back)));
    free(back);
    /* The minute change must update the clock without touching the
       rest of the canvas, and midnight must invalidate the date cache. */
    time_t now=time(NULL);
    struct tm *current=localtime(&now);
    assert(current);
    struct tm date=*current;
    date.tm_hour=12;date.tm_min=1;date.tm_sec=0;
    time_t a=mktime(&date);
    assert(smn_home_refresh_status(&g,a)==0);
    uint32_t *before=malloc(count*sizeof(*before));
    assert(before);
    memcpy(before,canvas,count*sizeof(*before));
    assert(smn_home_refresh_status(&g,a+60)==0);
    size_t top=(size_t)w*(size_t)smn_home_status_height(&g);
    assert(memcmp(before,canvas,top*sizeof(*before))!=0);
    assert(memcmp(before+top,canvas+top,(count-top)*sizeof(*before))==0);
    assert(smn_home_refresh_status(&g,a+86400)==1);
    free(before);
    click(w,h,SMN_HOME_PERSONAL,110,435,SMN_HOME_OPEN_EVERYDAY);
    click(w,h,SMN_HOME_PERSONAL,280,435,SMN_HOME_OPEN_MEDIA);
    click(w,h,SMN_HOME_PERSONAL,415,485,7);
    click(w,h,SMN_HOME_PERSONAL,415,410,3);
    click(w,h,SMN_HOME_PERSONAL,233,-150,SMN_HOME_PAGE_PERSONAL);
    click(w,h,SMN_HOME_PERSONAL,250,-150,SMN_HOME_PAGE_SIMPLE);
    int dock[]={0,1,5,2};
    int apps[]={6,3,4,7};
    for(int i=0;i<4;i++){
        click(w,h,SMN_HOME_PERSONAL,92+100*(float)i,-89,dock[i]);
        click(w,h,SMN_HOME_SIMPLE,92+100*(float)i,-89,dock[i]);
        click(w,h,SMN_HOME_SIMPLE,85+108*(float)i,-228,apps[i]);
    }
    click(w,h,SMN_HOME_EVERYDAY,111,-346,0);
    click(w,h,SMN_HOME_EVERYDAY,243,-346,1);
    click(w,h,SMN_HOME_EVERYDAY,375,-346,5);
    click(w,h,SMN_HOME_EVERYDAY,111,-216,6);
    click(w,h,SMN_HOME_EVERYDAY,243,-216,3);
    click(w,h,SMN_HOME_EVERYDAY,375,-216,4);
    click(w,h,SMN_HOME_MEDIA,111,-346,2);
    click(w,h,SMN_HOME_MEDIA,243,-346,3);
    click(w,h,SMN_HOME_MEDIA,375,-346,4);
    click(w,h,SMN_HOME_MEDIA,111,-216,6);
    click(w,h,SMN_HOME_EVERYDAY,416,-445,SMN_HOME_CLOSE_FOLDER);
    click(w,h,SMN_HOME_EVERYDAY,242,70,SMN_HOME_CLOSE_FOLDER);
    assert(smn_home_hit_test_view(w,h,-1,0,SMN_HOME_PERSONAL)==-1);
    for(int v=SMN_HOME_PERSONAL;v<=SMN_HOME_MEDIA;v++)
        click(w,h,(SMNHomeView)v,425,25,SMN_HOME_OPEN_CONTROL);
    SMNSettingsState quick={.show_cursor=1};
    assert(smn_home_render_control(&g,SMN_HOME_PERSONAL,&quick,now)==0);
    uint32_t *control_pixels=malloc(count*sizeof(*control_pixels));
    assert(control_pixels);
    memcpy(control_pixels,canvas,count*sizeof(*canvas));
    /* The static glass cache must not freeze the clock or controls. */
    assert(smn_home_render_control(&g,SMN_HOME_PERSONAL,&quick,now+60)==0);
    size_t header=(size_t)w*(size_t)(h/5);
    assert(memcmp(control_pixels,canvas,header*sizeof(*canvas))!=0);
    quick.show_cursor=0;
    assert(smn_home_render_control(&g,SMN_HOME_PERSONAL,&quick,now)==0);
    size_t edge=(size_t)w*(size_t)(h*2/3);
    assert(memcmp(control_pixels,canvas,edge*sizeof(*canvas))!=0);
    quick.show_cursor=1;
    assert(control_tap(&quick,w,h,100,460)==SMN_CONTROL_CHANGED);
    assert(quick.reduce_transparency==1);
    assert(smn_home_render_control(&g,SMN_HOME_PERSONAL,&quick,now)==0);
    assert(memcmp(control_pixels,canvas,count*sizeof(*canvas))!=0);
    assert(control_tap(&quick,w,h,242,460)==SMN_CONTROL_CHANGED);
    assert(quick.high_contrast==1);
    assert(control_tap(&quick,w,h,383,460)==SMN_CONTROL_CHANGED);
    assert(quick.show_cursor==0);
    assert(smn_home_render_control(&g,SMN_HOME_SIMPLE,&quick,now)==0);
    assert(control_tap(&quick,w,h,242,615)==SMN_CONTROL_SETTINGS);
    assert(control_tap(&quick,w,h,382,615)==SMN_CONTROL_LOCK);
    assert(control_tap(&quick,w,h,416,618)==SMN_CONTROL_LOCK);
    assert(control_tap(&quick,w,h,376,579)==SMN_CONTROL_NONE);
    assert(control_tap(&quick,w,h,433,42)==SMN_CONTROL_CLOSE);
    assert(control_tap(&quick,w,h,242,-26)==SMN_CONTROL_CLOSE);
    assert(control_tap(&quick,w,h,100,194)==SMN_CONTROL_NONE);
    assert(control_tap(&quick,w,h,100,460)==SMN_CONTROL_CHANGED);
    assert(control_tap(&quick,w,h,242,460)==SMN_CONTROL_CHANGED);
    assert(control_tap(&quick,w,h,383,460)==SMN_CONTROL_CHANGED);
    assert(!quick.reduce_transparency && !quick.high_contrast && quick.show_cursor);
    assert(smn_home_render_view(&g,SMN_HOME_SIMPLE,0,0)==0);
    assert(smn_home_refresh_status(&g,now)==0);
    assert(smn_home_render_lock(&g,&quick,a,0)==0);
    memcpy(control_pixels,canvas,count*sizeof(*canvas));
    assert(smn_home_render_lock(&g,&quick,a+60,0)==0);
    assert(memcmp(control_pixels,canvas,count*sizeof(*canvas))!=0);
    memcpy(control_pixels,canvas,count*sizeof(*canvas));
    int gesture_top=smn_home_lock_gesture_top(&g);
    assert(gesture_top>0);
    assert(smn_home_refresh_lock_gesture(&g,&quick,100)==0);
    size_t gesture_start=(size_t)gesture_top*(size_t)w;
    assert(memcmp(control_pixels,canvas,gesture_start*sizeof(*canvas))==0);
    assert(memcmp(control_pixels+gesture_start,canvas+gesture_start,
                  (count-gesture_start)*sizeof(*canvas))!=0);
    assert(smn_home_refresh_lock_gesture(&g,&quick,0)==0);
    assert(memcmp(control_pixels,canvas,count*sizeof(*canvas))==0);
    quick.reduce_transparency=1;quick.high_contrast=1;
    assert(smn_home_render_lock(&g,&quick,a+60,0)==0);
    assert(memcmp(control_pixels,canvas,count*sizeof(*canvas))!=0);
    assert(smn_home_render_view(&g,SMN_HOME_PERSONAL,0,0)==0);
    assert(smn_home_refresh_status(&g,now)==0);
    free(control_pixels);
    free(canvas);
    printf("SMN HOME + CONTROL + LOCK TEST %dx%d: OK\n",w,h);
}

int main(void)
{
    check_size(240,320);
    check_size(360,640);
    check_size(536,960);
    check_size(720,1280);
    smn_home_destroy();
    puts("SMN HOME TESTS PASSED");
    return 0;
}
