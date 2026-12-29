#define _POSIX_C_SOURCE 200809L
#include "smn-home.h"
#include "smn-input.h"
#include "smn-lock.h"
#include "smn-motion.h"
#include "smn-settings.h"
#include "smn-app-manager.h"
#include "smn-task-view.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CURSOR_W 18
#define CURSOR_H 24

typedef enum {
    SCREEN_HOME = 0,
    SCREEN_SETTINGS,
    SCREEN_CONTROL,
    SCREEN_FILES,
    SCREEN_TASKS,
    SCREEN_LOCK,
    SCREEN_UNLOCKING
} SMNScreen;

typedef struct {
    int x;
    int y;
    int valid;
    uint32_t saved[CURSOR_H][CURSOR_W];
} SMNCursor;

static int host_pointer;
static int profile_enabled;
static SMNTaskManager tasks;
static int nav_armed,task_view_dirty,theme_dirty;
static int files_touch_armed;

/* Opt-in CPU-side timings. They include the framebuffer copy, not the
 * compositor/display scanout, so do not claim hardware FPS. */
static int64_t profile_now_us(void)
{
    struct timespec ts;
    if(!profile_enabled || clock_gettime(CLOCK_MONOTONIC,&ts)<0)return -1;
    return (int64_t)ts.tv_sec*1000000 + ts.tv_nsec/1000;
}
static void profile_finish(const char *label,int64_t start)
{
    if(start<0)return;
    int64_t end=profile_now_us();
    if(end>=start)printf("SMN UI PERF: %s %.2f ms\n",label,(double)(end-start)/1000.0);
}


static void profile_frame(const char *label,int64_t start,int64_t rendered,
                          const SMNGfx *gfx)
{
    if(start<0 || rendered<start)return;
    int64_t end=profile_now_us();
    if(end>=rendered)
        printf("SMN UI PERF: %s %.2f ms (draw %.2f, present %.2f, write %zu pixels)\n",
            label,(double)(end-start)/1000.0,(double)(rendered-start)/1000.0,
            (double)(end-rendered)/1000.0,gfx->last_present_pixels);
}

/* Home produces canonical 0x00RRGGBB pixels. For the verified packed
   XRGB surface copy whole spans without an extra packing pass. */
static int direct_rows;
static int can_copy_rows(const SMNGfx *g)
{
    return g && !g->kms && g->canvas && g->framebuffer && !g->damage_shadow &&
        g->width>0 && g->height>0 && g->width<=4096 && g->height<=4096 &&
        g->var.bits_per_pixel==32 && !g->var.xoffset && !g->var.yoffset &&
        g->fix.line_length==(unsigned)g->width*4U &&
        g->framebuffer_size>=(size_t)g->height*g->fix.line_length &&
        g->var.red.offset==16 && g->var.green.offset==8 && !g->var.blue.offset &&
        g->var.red.length==8 && g->var.green.length==8 && g->var.blue.length==8 &&
        !g->var.transp.length && !g->var.red.msb_right &&
        !g->var.green.msb_right && !g->var.blue.msb_right;
}

static int submit_rows(SMNGfx *g,int top,int count)
{
    if(!g || top<0 || count<=0 || top>=g->height || count>g->height-top)
        return -1;
    if(!direct_rows || !can_copy_rows(g))
        return smn_gfx_present_rect(g,0,top,g->width,count);
    size_t offset=(size_t)top*(size_t)g->width;
    g->last_present_pixels=(size_t)count*(size_t)g->width;
    memcpy(g->framebuffer+offset*4U,g->canvas+offset,g->last_present_pixels*4U);
    return 0;
}

static int draw_guest_cursor(const SMNSettingsState *settings)
{
    return settings->show_cursor && !host_pointer;
}

static void cursor_restore(SMNGfx *gfx, SMNCursor *cursor)
{
    if (!cursor->valid)
        return;

    for (int y = 0; y < CURSOR_H; ++y) {
        for (int x = 0; x < CURSOR_W; ++x) {
            int sx = cursor->x + x;
            int sy = cursor->y + y;

            if (sx >= 0 && sx < gfx->width &&
                sy >= 0 && sy < gfx->height) {
                gfx->canvas[
                    (size_t)sy * (size_t)gfx->width + (size_t)sx
                ] = cursor->saved[y][x];
            }
        }
    }

    cursor->valid = 0;
}

static void cursor_capture(SMNGfx *gfx, SMNCursor *cursor)
{
    for (int y = 0; y < CURSOR_H; ++y) {
        for (int x = 0; x < CURSOR_W; ++x) {
            int sx = cursor->x + x;
            int sy = cursor->y + y;

            cursor->saved[y][x] = 0;

            if (sx >= 0 && sx < gfx->width &&
                sy >= 0 && sy < gfx->height) {
                cursor->saved[y][x] =
                    gfx->canvas[
                        (size_t)sy * (size_t)gfx->width + (size_t)sx
                    ];
            }
        }
    }

    cursor->valid = 1;
}

static void cursor_draw(SMNGfx *gfx, SMNCursor *cursor)
{
    int x = cursor->x;
    int y = cursor->y;

    smn_gfx_line(gfx, x, y, x, y+20, 0x101820, 255);
    smn_gfx_line(gfx, x, y, x+15, y+13, 0x101820, 255);
    smn_gfx_line(gfx, x+15, y+13, x+8, y+14, 0x101820, 255);
    smn_gfx_line(gfx, x+8, y+14, x+12, y+22, 0x101820, 255);
    smn_gfx_line(gfx, x+12, y+22, x+9, y+23, 0x101820, 255);
    smn_gfx_line(gfx, x+9, y+23, x+5, y+15, 0x101820, 255);
    smn_gfx_line(gfx, x+5, y+15, x, y+20, 0x101820, 255);

    smn_gfx_line(gfx, x+1, y+2, x+1, y+17, 0xFFFFFF, 255);
    smn_gfx_line(gfx, x+1, y+2, x+12, y+12, 0xFFFFFF, 255);
    smn_gfx_line(gfx, x+12, y+12, x+7, y+13, 0xFFFFFF, 255);
    smn_gfx_line(gfx, x+7, y+13, x+10, y+20, 0xFFFFFF, 255);
    smn_gfx_line(gfx, x+10, y+20, x+9, y+20, 0xFFFFFF, 255);
    smn_gfx_line(gfx, x+9, y+20, x+5, y+13, 0xFFFFFF, 255);
}

static void cursor_present(SMNGfx *gfx, SMNCursor *cursor)
{
    cursor_capture(gfx, cursor);
    cursor_draw(gfx, cursor);

    (void)smn_gfx_present_rect(
        gfx, cursor->x, cursor->y, CURSOR_W, CURSOR_H);
}

static void cursor_move(SMNGfx *gfx, SMNCursor *cursor,
                        const SMNInput *input, const SMNSettingsState *settings)
{
    if (cursor->x == input->pointer_x && cursor->y == input->pointer_y)
        return;
    int old_x=cursor->x,old_y=cursor->y,visible=cursor->valid;
    cursor_restore(gfx,cursor);
    cursor->x=input->pointer_x;
    cursor->y=input->pointer_y;
    if(draw_guest_cursor(settings)){
        cursor_capture(gfx,cursor);
        cursor_draw(gfx,cursor);
        if(gfx->kms){(void)smn_gfx_present(gfx);return;}
        int left=old_x<cursor->x?old_x:cursor->x;
        int top=old_y<cursor->y?old_y:cursor->y;
        int dx=abs(cursor->x-old_x),dy=abs(cursor->y-old_y);
        if(visible && dx<CURSOR_W && dy<CURSOR_H &&
           (dx+CURSOR_W)*(dy+CURSOR_H)<=2*CURSOR_W*CURSOR_H){
            (void)smn_gfx_present_rect(gfx,left,top,dx+CURSOR_W,dy+CURSOR_H);
            return;
        }
        (void)smn_gfx_present_rect(gfx,cursor->x,cursor->y,CURSOR_W,CURSOR_H);
    }
    if(visible)
        (void)smn_gfx_present_rect(gfx,old_x,old_y,CURSOR_W,CURSOR_H);
}

static int refresh_lock(SMNGfx *gfx,SMNCursor *cursor,
                        const SMNSettingsState *settings,int progress,int full)
{
    cursor_restore(gfx,cursor);
    int result=full ? smn_home_render_lock(gfx,settings,time(NULL),progress)
                    : smn_home_refresh_lock_gesture(gfx,settings,progress);
    if(result<0)return -1;
    if(draw_guest_cursor(settings)){
        cursor_capture(gfx,cursor);
        cursor_draw(gfx,cursor);
    }
    if(full)return submit_rows(gfx,0,gfx->height);
    int top=smn_home_lock_gesture_top(gfx);
    if(top<0)return -1;
    return submit_rows(gfx,top,gfx->height-top);
}

static const char *screen_name(SMNScreen screen,SMNHomeView view)
{
    return screen==SCREEN_LOCK?"Lock":
        screen==SCREEN_SETTINGS?"Settings":
        screen==SCREEN_CONTROL?"Control Center":
        screen==SCREEN_FILES?"Files":
        screen==SCREEN_TASKS?"Recent apps":
        view==SMN_HOME_EVERYDAY?"Everyday folder":
        view==SMN_HOME_MEDIA?"Media folder":"Home";
}

static int draw_screen(SMNGfx *gfx,SMNScreen screen,SMNHomeView view,
                       const SMNSettingsState *settings)
{
    int result;

    if (screen == SCREEN_LOCK)
        result = smn_home_render_lock(gfx, settings, time(NULL), 0);
    else if (screen == SCREEN_SETTINGS || screen == SCREEN_FILES){
        int app=screen==SCREEN_FILES?SMN_APP_FILES:SMN_APP_SETTINGS;
        const SMNAppManager *task=smn_task_peek(&tasks,app);
        result=smn_app_alive(task) && task->frame_valid?
            smn_app_copy(task,app,gfx):smn_task_loading_render(gfx,app,settings);
    }else if(screen==SCREEN_TASKS)
        result=smn_task_view_render(gfx,&tasks,settings);
    else if (screen == SCREEN_CONTROL)
        result = smn_home_render_control(gfx, view, settings, time(NULL));
    else
        result = smn_home_render_view(gfx, view,
            settings->reduce_transparency, settings->high_contrast);

    return result;
}

/* Copy changed spans from a fresh rendered scene. Compare RAM buffers,
   never read the slow framebuffer. Small chunks preserve unchanged wallpaper
   and static UI during a transition or a live Control Center refresh. */
static size_t commit_changed_rows(SMNGfx *g,const uint32_t *target,int top,int rows)
{
    size_t written=0;
    for(int y=top;y<top+rows;++y){
        size_t offset=(size_t)y*(size_t)g->width;
        uint32_t *dst=g->canvas+offset;
        const uint32_t *src=target+offset;
        if(!memcmp(dst,src,(size_t)g->width*4U))continue;
        int x=0;
        while(x<g->width){
            int n=g->width-x<32?g->width-x:32;
            if(!memcmp(dst+x,src+x,(size_t)n*4U)){x+=n;continue;}
            int left=x;
            x+=n;
            while(x<g->width){
                n=g->width-x<32?g->width-x:32;
                if(!memcmp(dst+x,src+x,(size_t)n*4U))break;
                x+=n;
            }
            size_t count=(size_t)(x-left);
            memcpy(dst+left,src+left,count*4U);
            memcpy(g->framebuffer+(offset+(size_t)left)*4U,
                   src+left,count*4U);
            written+=count;
        }
    }
    g->last_present_pixels=written;
    return written;
}

static int render_screen(
    SMNGfx *gfx,
    SMNCursor *cursor,
    SMNScreen screen,
    SMNHomeView view,
    const SMNSettingsState *settings)
{
    int64_t started=profile_now_us();
    int diff=direct_rows && can_copy_rows(gfx) &&
             !cursor->valid && !draw_guest_cursor(settings);
    cursor_restore(gfx,cursor);
    size_t n=(size_t)gfx->width*(size_t)gfx->height;
    uint32_t *next=diff && n<=2097152U?malloc(n*4U):NULL;
    if(next){
        SMNGfx target=*gfx;
        target.canvas=next;
        int result=draw_screen(&target,screen,view,settings);
        if(result==0){
            int64_t rendered=profile_now_us();
            (void)commit_changed_rows(gfx,next,0,gfx->height);
            profile_frame(screen_name(screen,view),started,rendered,gfx);
        }
        free(next);
        return result;
    }
    int result=draw_screen(gfx,screen,view,settings);

    if (result < 0)
        return -1;

    cursor->valid = 0;

    if (draw_guest_cursor(settings)) {
        cursor_capture(gfx, cursor);
        cursor_draw(gfx, cursor);
    }
    int64_t rendered=profile_now_us();
    result=submit_rows(gfx,0,gfx->height);
    if(result==0){
        profile_frame(screen_name(screen,view),started,rendered,gfx);
    }
    return result;
}

typedef struct {
    uint32_t *home;
    uint32_t *origin;
    const uint32_t *wallpaper;
    SMNMotionPlan plan;
    int rate, ticks, kms;
    SMNScreen destination;
    SMNHomeView destination_view;
    int unlocking;
    int64_t started_ms;
    int last_tick;
    int presented_frames;
    int64_t sum_us;
    int64_t max_us;
    int64_t present_us;
    size_t written_pixels;
    uint64_t flips_before, first_flip_us, last_flip_us;
    unsigned flip_frames;
} SMNUnlockAnimation;

static int64_t monotonic_ms(void)
{
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t)<0)return -1;
    return (int64_t)t.tv_sec*1000 + t.tv_nsec/1000000;
}

static void animation_destroy(SMNUnlockAnimation *animation)
{
    free(animation->home);
    free(animation->origin);
    smn_motion_destroy(&animation->plan);
    *animation=(SMNUnlockAnimation){0};
}

static int begin_transition(SMNGfx *gfx,SMNCursor *cursor,SMNScreen *screen,
                        SMNHomeView view,const SMNSettingsState *settings,
                        SMNUnlockAnimation *animation,int unlocking,
                        SMNScreen source,SMNHomeView source_view)
{
    int64_t started=profile_now_us();
    SMNScreen destination=*screen;
    size_t n=(size_t)gfx->width*(size_t)gfx->height;
    /* If we have a visible software cursor, first erase its old framebuffer
       pixels, so the RAM and display agree when the new transition begins. */
    if(cursor->valid){
        cursor_restore(gfx,cursor);
        if(!gfx->kms && smn_gfx_present_rect(gfx,cursor->x,cursor->y,CURSOR_W,CURSOR_H)<0)
            return -1;
    }
    animation_destroy(animation);
    /* A slow legacy framebuffer should not animate by showing broken
       slices of the interface. Switch cleanly if KMS is unavailable. */
    if(!gfx->kms || n>2097152U)
        return render_screen(gfx,cursor,destination,view,settings);
    animation->home=malloc(n*sizeof(*animation->home));
    animation->origin=malloc(n*sizeof(*animation->origin));
    if(!animation->home || !animation->origin){
        animation_destroy(animation);
        return render_screen(gfx,cursor,destination,view,settings);
    }
    memcpy(animation->origin,gfx->canvas,n*4U);
    SMNGfx target=*gfx;
    target.canvas=animation->home;
    if(draw_screen(&target,destination,view,settings)<0){
        animation_destroy(animation);
        return -1;
    }
    if(smn_motion_plan(&animation->plan,animation->origin,animation->home,
                       gfx->width,gfx->height)<0 || !animation->plan.count){
        animation_destroy(animation);
        return render_screen(gfx,cursor,destination,view,settings);
    }
    animation->kms=1;
    animation->rate=gfx->refresh_hz>=24?
        (gfx->refresh_hz>90?90:gfx->refresh_hz):60;
    animation->ticks=(animation->rate*250+999)/1000;
    animation->flips_before=gfx->completed_flips;
    animation->destination=destination;
    animation->destination_view=view;
    animation->unlocking=unlocking;
    /* Home pages, lock and Control Center exchange whole layers over
       the wallpaper. Fade through the backdrop to avoid double text.
       Folder and Settings surfaces use a direct dissolve. */
    int source_page=source==SCREEN_HOME &&
        (source_view==SMN_HOME_PERSONAL || source_view==SMN_HOME_SIMPLE);
    int dest_page=destination==SCREEN_HOME &&
        (view==SMN_HOME_PERSONAL || view==SMN_HOME_SIMPLE);
    if(source==SCREEN_CONTROL || destination==SCREEN_CONTROL ||
       source==SCREEN_FILES || destination==SCREEN_FILES ||
       (source_page && dest_page) ||
       (source==SCREEN_LOCK && dest_page) ||
       (source_page && destination==SCREEN_LOCK))
        animation->wallpaper=smn_home_wallpaper(gfx);
    profile_finish(unlocking?"Unlock preparation":"Transition preparation",started);
    animation->started_ms=monotonic_ms();
    if(animation->started_ms<0){
        animation_destroy(animation);
        return render_screen(gfx,cursor,destination,view,settings);
    }
    *screen=SCREEN_UNLOCKING;
    return 0;
}

static int begin_unlock(SMNGfx *gfx,SMNCursor *cursor,SMNScreen *screen,
                        SMNHomeView *view,const SMNSettingsState *settings,
                        SMNUnlockAnimation *animation)
{
    *view=SMN_HOME_PERSONAL;
    *screen=SCREEN_HOME;
    return begin_transition(gfx,cursor,screen,*view,settings,animation,1,
                            SCREEN_LOCK,SMN_HOME_PERSONAL);
}

/* Prime the expensive Home/Control Center caches while the lock screen
   is idle; this never submits to the framebuffer. */
static int warm_home(SMNGfx *gfx,const SMNSettingsState *settings)
{
    size_t n=(size_t)gfx->width*(size_t)gfx->height;
    if(n>2097152U)return 0;
    uint32_t *pixels=malloc(n*4U);
    if(!pixels)return 0;
    SMNGfx target=*gfx;
    target.canvas=pixels;
    int64_t started=profile_now_us();
    int result=draw_screen(&target,SCREEN_CONTROL,SMN_HOME_PERSONAL,settings);
    profile_finish("Idle Home + Control cache",started);
    free(pixels);
    return result;
}

/* Ease complete layers over 250 ms. Absolute deadlines keep the
   animation duration stable even when a frame misses its budget. */
enum { UNLOCK_MS=250 };
static int unlock_timeout(const SMNUnlockAnimation *a,int64_t now)
{
    if(now<0)return 0;
    int rate=a->rate>0?a->rate:60;
    int64_t due=a->started_ms+((a->last_tick+(a->kms?0:1))*1000+rate-1)/rate;
    return now>=due?0:(int)(due-now);
}
static int animate_unlock(SMNGfx *gfx,SMNCursor *cursor,SMNScreen *screen,
                          const SMNInput *input,const SMNSettingsState *settings,
                          SMNUnlockAnimation *animation)
{
    int64_t now=monotonic_ms();
    int64_t elapsed=now<0?UNLOCK_MS:now-animation->started_ms;
    if(elapsed<0)elapsed=0;
    if(elapsed>UNLOCK_MS)elapsed=UNLOCK_MS;
    int tick=(int)(elapsed*animation->rate/1000)+(animation->kms?1:0);
    if(elapsed==UNLOCK_MS || tick>animation->ticks)tick=animation->ticks;
    if(tick<=animation->last_tick)return 0;
    int64_t frame_start=profile_now_us();
    int old_visible=cursor->valid;
    cursor_restore(gfx,cursor);
    cursor->x=input->pointer_x;
    cursor->y=input->pointer_y;
    unsigned progress=(unsigned)(tick*256/animation->ticks);
    smn_motion_compose(&animation->plan,gfx->canvas,
                       animation->origin,animation->home,
                       animation->wallpaper,progress);
    if(draw_guest_cursor(settings)){
        cursor_capture(gfx,cursor);
        cursor_draw(gfx,cursor);
    }
    int64_t rendered=profile_now_us();
    int rc=old_visible || cursor->valid?smn_gfx_present(gfx):
        smn_gfx_present_rect(gfx,0,animation->plan.top,gfx->width,
                            animation->plan.bottom-animation->plan.top);
    if(rc<0)return -1;
    if(gfx->kms){
        if(!animation->flip_frames)animation->first_flip_us=gfx->last_flip_us;
        animation->last_flip_us=gfx->last_flip_us;
        animation->flip_frames++;
    }else if(tick<animation->ticks){
        /* KMS failed and the graphics layer recovered on fbdev.
           Finish at a complete frame, never animate a slow fallback. */
        cursor_restore(gfx,cursor);
        smn_motion_compose(&animation->plan,gfx->canvas,
                           animation->origin,animation->home,
                           animation->wallpaper,256);
        if(draw_guest_cursor(settings)){
            cursor_capture(gfx,cursor);
            cursor_draw(gfx,cursor);
        }
        if(smn_gfx_present(gfx)<0)return -1;
        tick=animation->ticks;
    }
    animation->last_tick=tick;
    if(frame_start>=0){
        int64_t end=profile_now_us();
        if(end>=frame_start){
            int64_t duration=end-frame_start;
            animation->presented_frames++;
            animation->sum_us+=duration;
            if(rendered>=frame_start && end>=rendered)
                animation->present_us+=end-rendered;
            animation->written_pixels+=gfx->last_present_pixels;
            if(duration>animation->max_us)animation->max_us=duration;
        }
    }
    if(tick==animation->ticks){
        if(profile_enabled && animation->presented_frames>0){
            int64_t wall=monotonic_ms()-animation->started_ms;
            printf("SMN UI PERF: %s %d submitted frames, %lld ms elapsed, mean %.2f ms, max %.2f ms\n",
                animation->unlocking?"Unlock":screen_name(animation->destination,animation->destination_view),
                animation->presented_frames,(long long)wall,
                (double)animation->sum_us/(1000.0*animation->presented_frames),
                (double)animation->max_us/1000.0);
            printf("SMN UI PERF: Transition mean present %.2f ms, wrote %zu pixels total\n",
                (double)animation->present_us/(1000.0*animation->presented_frames),
                animation->written_pixels);
        }
        if(profile_enabled && gfx->kms){
            uint64_t completed=gfx->completed_flips-animation->flips_before;
            printf("SMN KMS PERF: %llu completed flips / %d target frames, mode %d Hz",
                   (unsigned long long)completed,animation->ticks,gfx->refresh_hz);
            if(animation->flip_frames>1 && animation->last_flip_us>animation->first_flip_us)
                printf(", event cadence %.1f FPS",
                   (double)(animation->flip_frames-1)*1000000.0/
                   (double)(animation->last_flip_us-animation->first_flip_us));
            putchar('\n');
        }
        *screen=animation->destination;
        int unlocking=animation->unlocking;
        animation_destroy(animation);
        if(unlocking)puts("SMN LOCK: unlocked");
    }
    return 0;
}

static void report_unavailable_app(int target)
{
    static const char *apps[8] = {
        "PHONE", "MESSAGES", "CAMERA", "GALLERY",
        "MUSIC", "BROWSER", "FILES", "SETTINGS"
    };

    if (target >= 0 && target < 8)
        printf("SMN APP MANAGER: %s is not implemented yet\n",
               apps[target]);

}

static int is_app_screen(SMNScreen screen)
{
    return screen==SCREEN_FILES || screen==SCREEN_SETTINGS;
}
static int app_for_screen(SMNScreen screen)
{
    return screen==SCREEN_FILES?SMN_APP_FILES:screen==SCREEN_SETTINGS?SMN_APP_SETTINGS:0;
}
static int prefs_differ(const SMNSettingsState *a,const SMNSettingsState *b)
{
    return a->show_cursor!=b->show_cursor ||
           a->reduce_transparency!=b->reduce_transparency ||
           a->high_contrast!=b->high_contrast;
}
static int navigate(SMNGfx *gfx,SMNCursor *cursor,SMNScreen *screen,
                    SMNHomeView view,const SMNSettingsState *settings,
                    SMNUnlockAnimation *animation,SMNScreen destination)
{
    SMNScreen source=*screen;
    files_touch_armed=0;nav_armed=0;
    animation_destroy(animation);
    *screen=destination;
    if(begin_transition(gfx,cursor,screen,view,settings,animation,0,source,view)<0){
        *screen=destination;
        return render_screen(gfx,cursor,destination,view,settings);
    }
    return 0;
}
static int return_from_app(SMNGfx *gfx,SMNCursor *cursor,SMNScreen *screen,
                           SMNHomeView view,const SMNSettingsState *settings,
                           SMNUnlockAnimation *animation,int failed)
{
    int app=app_for_screen(*screen==SCREEN_UNLOCKING?animation->destination:*screen);
    files_touch_armed=0;
    if(failed){
        puts("SMN TASK: foreground app failed, recovering Home");
        animation_destroy(animation);*screen=SCREEN_HOME;
        return render_screen(gfx,cursor,SCREEN_HOME,view,settings);
    }
    if(app)printf("SMN TASK: %s moved to background\n",smn_app_name(app));
    return navigate(gfx,cursor,screen,view,settings,animation,SCREEN_HOME);
}

static int open_app(int app,SMNGfx *gfx,SMNCursor *cursor,SMNScreen *screen,
                    SMNHomeView view,const SMNSettingsState *settings,
                    SMNUnlockAnimation *animation)
{
    SMNScreen source=*screen;
    files_touch_armed=0;
    if(smn_task_open(&tasks,app,gfx->width,gfx->height,settings)<0){
        puts("SMN TASK: launch unavailable, shell stays available");
        return -1;
    }
    SMNAppManager *task=smn_task_get(&tasks,app);
    *screen=app==SMN_APP_FILES?SCREEN_FILES:SCREEN_SETTINGS;
    task_view_dirty=1;
    if(!task->frame_valid){
        /* Show a real loading state immediately; the event loop continues
           accepting Home/Lock/Recents while the worker renders. */
        animation_destroy(animation);
        return render_screen(gfx,cursor,*screen,view,settings);
    }
    if(begin_transition(gfx,cursor,screen,view,settings,animation,0,source,view)<0){
        *screen=SCREEN_HOME;
        return render_screen(gfx,cursor,*screen,view,settings);
    }
    /* Keep dirty if a newer frame arrives during this transition. */
    task->dirty=0;
    return 0;
}

static int app_action(int command,int x,int y,int direction,
                      SMNGfx *gfx,SMNCursor *cursor,SMNScreen *screen,
                      SMNHomeView view,SMNSettingsState *settings,
                      SMNUnlockAnimation *animation)
{
    if(!command)return 0;
    SMNAppManager *task=smn_task_get(&tasks,app_for_screen(*screen));
    if(!smn_app_alive(task))
        return return_from_app(gfx,cursor,screen,view,settings,animation,1);
    if(command==SMN_APP_BACK && task->pending)
        return return_from_app(gfx,cursor,screen,view,settings,animation,0);
    /* No unbounded tap queue. The user may always navigate away. */
    int rc=smn_app_request(task,command,x,y,direction,settings);
    if(rc<0)return return_from_app(gfx,cursor,screen,view,settings,animation,1);
    return 0;
}

/* Process replies from every task, including background apps. Never wait
   for a reply here, and never read a worker-owned buffer while it writes. */
static int service_tasks(SMNGfx *gfx,SMNCursor *cursor,SMNScreen *screen,
                         SMNHomeView view,SMNSettingsState *settings,
                         SMNUnlockAnimation *animation)
{
    int active=app_for_screen(*screen==SCREEN_UNLOCKING?animation->destination:*screen);
    int active_result=SMN_APP_IDLE;
    SMNSettingsState old=*settings;
    for(int app=1;app<=SMN_TASK_CAPACITY;app++){
        SMNAppManager *task=smn_task_get(&tasks,app);
        int result=smn_app_pump(task,settings);
        if(result!=SMN_APP_IDLE){
            task_view_dirty=1;
            if(app==active)active_result=result;
        }
    }
    if(prefs_differ(&old,settings)){
        theme_dirty=1;
        if(smn_settings_save(settings)<0)perror("SMN SETTINGS: save failed");
        else puts("SMN SETTINGS: saved");
    }
    if(active && (active_result==SMN_APP_ERROR || active_result==SMN_APP_STOPPED ||
        !smn_app_alive(smn_task_get(&tasks,active))))
        return return_from_app(gfx,cursor,screen,view,settings,animation,1);
    if(active && active_result==SMN_APP_HOME)
        return return_from_app(gfx,cursor,screen,view,settings,animation,0);
    if(*screen==SCREEN_UNLOCKING)return 0;
    if(active){
        SMNAppManager *task=smn_task_get(&tasks,active);
        if(task->dirty || theme_dirty){
            task->dirty=0;theme_dirty=0;
            if(render_screen(gfx,cursor,*screen,view,settings)<0)
                return return_from_app(gfx,cursor,screen,view,settings,animation,1);
        }
        if(task->frame_valid && !task->pending &&
           prefs_differ(&task->frame_preferences,settings) &&
           smn_app_request(task,SMN_APP_REFRESH,0,0,0,settings)<0)
            return return_from_app(gfx,cursor,screen,view,settings,animation,1);
    }else if((*screen==SCREEN_TASKS && task_view_dirty) || theme_dirty){
        task_view_dirty=0;theme_dirty=0;
        if(render_screen(gfx,cursor,*screen,view,settings)<0)return -1;
    }
    return 0;
}

/* Reserve a small central strip for system navigation. Short tap = Home;
   upward swipe = Recents. No app receives the press or release. */
static int nav_input(const SMNInput *input,int width,int height)
{
    if(input->pointer_cancelled){nav_armed=0;return 0;}
    if(input->left_pressed && input->press_y>=height-height/20 &&
       abs(input->press_x-width/2)<width/5)nav_armed=1;
    if(!nav_armed)return 0;
    if(!input->left_released)return -1;
    nav_armed=0;
    int dy=input->press_y-input->release_y;
    int dx=abs(input->press_x-input->release_x);
    if(dy>height/12 && dy>dx)return 2;
    if(abs(dy)<height/20 && dx<width/8)return 1;
    return -1;
}

/* A stale launcher release cannot activate a Files row. */
static int files_input(const SMNInput *input,int height,int *x,int *y,int *direction)
{
    if(input->pointer_cancelled){files_touch_armed=0;return 0;}
    if(input->wheel_y){*direction=input->wheel_y<0?1:-1;return SMN_APP_SCROLL;}
    if(input->enter_pressed){*x=input->pointer_x;*y=input->pointer_y;return SMN_APP_TAP;}
    if(input->left_pressed)files_touch_armed=1;
    if(!input->left_released || !files_touch_armed)return 0;
    files_touch_armed=0;
    int dx=input->release_x-input->press_x,dy=input->release_y-input->press_y;
    int threshold=height/20;
    if(abs(dy)>threshold && abs(dy)>abs(dx)){
        *direction=dy<0?1:-1;return SMN_APP_SCROLL;
    }
    if(abs(dx)>threshold/2 || abs(dy)>threshold/2)return 0;
    *x=input->release_x;*y=input->release_y;
    return SMN_APP_TAP;
}

static void activate(
    int target,
    SMNGfx *gfx,
    SMNCursor *cursor,
    SMNScreen *screen,
    SMNHomeView *view,
    SMNSettingsState *settings,
    SMNUnlockAnimation *animation)
{
    SMNScreen source=*screen;
    SMNHomeView source_view=*view;
    if (*screen == SCREEN_TASKS) {
        int hit=smn_task_view_hit(&tasks,gfx->width,gfx->height,cursor->x,cursor->y);
        if(hit==SMN_TASK_VIEW_HOME)
            (void)navigate(gfx,cursor,screen,*view,settings,animation,SCREEN_HOME);
        else if(hit<0){
            smn_app_stop(smn_task_get(&tasks,-hit));
            task_view_dirty=0;
            (void)render_screen(gfx,cursor,*screen,*view,settings);
        }else if(hit>0)
            (void)open_app(hit,gfx,cursor,screen,*view,settings,animation);
        return;
    }
    if (*screen == SCREEN_CONTROL) {
        int action = smn_control_handle_tap(settings, gfx->width, gfx->height,
                                             cursor->x, cursor->y);
        if (action == SMN_CONTROL_NONE) return;
        if (action == SMN_CONTROL_CHANGED) {
            if (smn_settings_save(settings) < 0)
                perror("SMN CONTROL: save failed");
            else
                puts("SMN CONTROL: settings saved");
        } else if (action == SMN_CONTROL_CLOSE) {
            *screen = SCREEN_HOME;
        } else if (action == SMN_CONTROL_LOCK) {
            *screen = SCREEN_LOCK;
            nav_armed=0;files_touch_armed=0;
            *view = SMN_HOME_PERSONAL;
            puts("SMN LOCK: locked");
        } else if (action == SMN_CONTROL_SETTINGS) {
            (void)open_app(SMN_APP_SETTINGS,gfx,cursor,screen,*view,settings,animation);
            return;
        }
        int rc=action==SMN_CONTROL_CHANGED?
            render_screen(gfx,cursor,*screen,*view,settings):
            begin_transition(gfx,cursor,screen,*view,settings,animation,0,source,source_view);
        if (rc<0)puts("SMN CONTROL: render failed");
        return;
    }
    if (is_app_screen(*screen)) {
        (void)app_action(SMN_APP_TAP,cursor->x,cursor->y,0,
                         gfx,cursor,screen,*view,settings,animation);
        return;
    }
    if (*screen == SCREEN_HOME) {
        if (target == SMN_HOME_OPEN_CONTROL) {
            *screen = SCREEN_CONTROL;
            if (begin_transition(gfx,cursor,screen,*view,settings,animation,0,source,source_view)<0) {
                *screen = SCREEN_HOME;
                puts("SMN CONTROL: render failed");
            } else puts("SMN CONTROL: opened");
            return;
        }
        if (target >= SMN_HOME_PAGE_PERSONAL &&
            target <= SMN_HOME_CLOSE_FOLDER) {
            switch (target) {
            case SMN_HOME_PAGE_PERSONAL:
            case SMN_HOME_CLOSE_FOLDER: *view = SMN_HOME_PERSONAL; break;
            case SMN_HOME_PAGE_SIMPLE: *view = SMN_HOME_SIMPLE; break;
            case SMN_HOME_OPEN_EVERYDAY: *view = SMN_HOME_EVERYDAY; break;
            case SMN_HOME_OPEN_MEDIA: *view = SMN_HOME_MEDIA; break;
            default: return;
            }
            if(*view==source_view)return;
            if (begin_transition(gfx,cursor,screen,*view,settings,animation,0,source,source_view)<0)
                puts("SMN HOME: render failed");
            return;
        }
        if (target == 6 || target == 7) {
            (void)open_app(target==6?SMN_APP_FILES:SMN_APP_SETTINGS,
                           gfx,cursor,screen,*view,settings,animation);
            return;
        }
        report_unavailable_app(target);
    }
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *profile=getenv("SMN_UI_PROFILE");
    profile_enabled=profile && !strcmp(profile,"1");

    SMNGfx gfx;

    if (smn_gfx_init(&gfx) < 0) {
        perror("SMN Home: framebuffer");
        return 1;
    }

    /* Home owns the framebuffer while it runs; the console is only
       started after Home exits. Set SMN_GFX_FULL_PRESENT=1 to bypass
       the shadow cache when debugging other framebuffer writers. */
    const char *full_present=getenv("SMN_GFX_FULL_PRESENT");
    const char *legacy=getenv("SMN_GFX_COMPAT");
    direct_rows=can_copy_rows(&gfx) && (!legacy || strcmp(legacy,"1")) &&
                (!full_present || strcmp(full_present,"1"));
    if(gfx.kms)
        printf("SMN MOTION: complete-layer fades, %d Hz KMS pacing\n",gfx.refresh_hz);
    else if(direct_rows)
        puts("SMN GFX: direct XRGB rows, clean static screen changes");
    else if((!full_present || strcmp(full_present,"1")) &&
       smn_gfx_enable_damage(&gfx)==0)
        puts("SMN GFX: damage-aware bulk present");
    else
        puts("SMN GFX: full bulk present");

    SMNSettingsState settings;
    smn_settings_init(&settings);

    if (smn_settings_load(&settings) < 0)
        puts("SMN SETTINGS: using defaults");
    else
        puts("SMN SETTINGS: configuration loaded");

    SMNCursor cursor = {0};
    SMNScreen screen = SCREEN_LOCK;
    SMNLockState lock = {0};
    SMNUnlockAnimation animation={0};
    SMNHomeView view = SMN_HOME_PERSONAL;

    int64_t initial_started=profile_now_us();
    if (smn_home_render_lock(&gfx, &settings, time(NULL), 0) < 0) {
        fprintf(stderr, "SMN Home: initial render failed\n");
        smn_home_destroy();
        smn_gfx_destroy(&gfx);
        return 1;
    }

    int64_t initial_rendered=profile_now_us();
    if (submit_rows(&gfx,0,gfx.height) < 0) {
        fprintf(stderr, "SMN Home: initial framebuffer present failed\n");
        smn_home_destroy();
        smn_gfx_destroy(&gfx);
        return 1;
    }

    profile_frame("First lock frame",initial_started,initial_rendered,&gfx);
    SMNInput input;

    if (smn_input_open(&input, gfx.width, gfx.height) < 0) {
        smn_home_destroy();
        smn_gfx_destroy(&gfx);
        return 1;
    }

    const char *pointer_mode = getenv("SMN_HOST_POINTER");
    host_pointer = pointer_mode && !strcmp(pointer_mode,"1") &&
                   input.absolute_count > 0;
    puts(host_pointer ? "SMN INPUT: QEMU host pointer enabled" :
                        "SMN INPUT: guest pointer mode");
    cursor.x = input.pointer_x;
    cursor.y = input.pointer_y;

    if (draw_guest_cursor(&settings))
        cursor_present(&gfx, &cursor);

    puts("SMN HOME PROCESS: running");
    puts("SMN INPUT: mouse click / keyboard Enter");
    puts("SMN INPUT: F2 locks. F3 recent apps. Home backgrounds an app.");
    puts("SMN INPUT: Tap bottom for Home; swipe bottom upward for recent apps.");
    puts("SMN LOCK: locked");
    puts("SMN INPUT: ESC returns Home or exits Home after unlock");

    int running = 1;
    int warm_pending=1;
    time_t last_minute = time(NULL) / 60;

    while (running) {
        /* poll wakes immediately for input. In idle, wait for the next
           minute, with a 5s cap for wall clock corrections. */
        struct timespec wall_now;
        int timeout=1000;
        if(screen==SCREEN_UNLOCKING)timeout=unlock_timeout(&animation,monotonic_ms());
        else if(clock_gettime(CLOCK_REALTIME,&wall_now)==0){
            timeout=60000-(int)(wall_now.tv_sec%60)*1000-(int)(wall_now.tv_nsec/1000000);
            if(timeout>5000)timeout=5000;
            if(wall_now.tv_sec/60!=last_minute)timeout=0;
        }
        timeout=smn_tasks_timeout(&tasks,timeout);
        int task_fds[SMN_TASK_CAPACITY];
        int task_count=smn_tasks_fds(&tasks,task_fds);
        if(warm_pending && screen==SCREEN_LOCK && !lock.tracking && timeout>200)timeout=200;
        int rc = smn_input_poll_with_fds(&input,timeout,task_fds,(size_t)task_count);

        if (rc < 0)
            break;

        if(warm_pending && screen==SCREEN_LOCK && !lock.tracking && rc==0){
            warm_pending=0;
            (void)warm_home(&gfx,&settings);
        }
        SMNScreen source=screen;
        SMNHomeView source_view=view;
        if (input.lock_pressed && screen != SCREEN_LOCK) {
            animation_destroy(&animation);
            nav_armed=0;files_touch_armed=0;
            smn_lock_reset(&lock);
            screen = SCREEN_LOCK;
            view = SMN_HOME_PERSONAL;
            if(begin_transition(&gfx,&cursor,&screen,view,&settings,&animation,0,source,source_view)<0)
                break;
            puts("SMN LOCK: locked");
            continue;
        }

        if(service_tasks(&gfx,&cursor,&screen,view,&settings,&animation)<0)break;

        /* Never let task switching bypass the lock or an unlock transition. */
        int nav_allowed=screen!=SCREEN_LOCK &&
            !(screen==SCREEN_UNLOCKING && (animation.unlocking || animation.destination==SCREEN_LOCK));
        if(nav_allowed){
            int nav=nav_input(&input,gfx.width,gfx.height);
            if(input.tasks_pressed || nav==2){
                SMNScreen destination=screen==SCREEN_TASKS ||
                    (screen==SCREEN_UNLOCKING && animation.destination==SCREEN_TASKS)?
                    SCREEN_HOME:SCREEN_TASKS;
                if(navigate(&gfx,&cursor,&screen,view,&settings,&animation,destination)<0)break;
                continue;
            }
            if(input.home_pressed || nav==1){
                view=SMN_HOME_PERSONAL;
                if(navigate(&gfx,&cursor,&screen,view,&settings,&animation,SCREEN_HOME)<0)break;
                continue;
            }
            if(nav<0 && screen!=SCREEN_UNLOCKING)continue;
        }

        if (screen == SCREEN_UNLOCKING) {
            if(animate_unlock(&gfx,&cursor,&screen,&input,&settings,&animation)<0)
                break;
            /* Drop app actions during this short transition. */
            continue;
        }

        /* Locked input is routed exclusively to the lock state. The release
           or Enter event that unlocks never reaches the application router. */
        if (screen == SCREEN_LOCK) {
            cursor_move(&gfx,&cursor,&input,&settings);
            int action=smn_lock_update(&lock,&input);
            time_t minute=time(NULL)/60;
            int full=minute!=last_minute;
            last_minute=minute;
            if(action==SMN_LOCK_UNLOCK){
                if(begin_unlock(&gfx,&cursor,&screen,&view,&settings,&animation)<0)
                    break;
                if(screen==SCREEN_HOME)puts("SMN LOCK: unlocked");
            } else if(action==SMN_LOCK_REDRAW || full){
                if(refresh_lock(&gfx,&cursor,&settings,lock.progress,full)<0)
                    break;
            }
            continue;
        }

        if (input.escape_pressed) {
            if(is_app_screen(screen)){
                files_touch_armed=0;
                if(app_action(SMN_APP_BACK,0,0,0,&gfx,&cursor,&screen,view,&settings,&animation)<0)break;
                continue;
            }
            if (screen == SCREEN_CONTROL || screen == SCREEN_TASKS) {
                screen = SCREEN_HOME;

                if (begin_transition(&gfx,&cursor,&screen,view,&settings,&animation,0,source,source_view)<0)
                    break;

                puts("SMN UI: returned to Home");
            } else if (view == SMN_HOME_EVERYDAY || view == SMN_HOME_MEDIA) {
                view = SMN_HOME_PERSONAL;
                if (begin_transition(&gfx,&cursor,&screen,view,&settings,&animation,0,source,source_view)<0)
                    break;
            } else {
                puts("SMN HOME: exit requested");
                running = 0;
            }

            continue;
        }

        cursor_move(&gfx,&cursor,&input,&settings);

        if(screen==SCREEN_FILES){
            int x=0,y=0,direction=0;
            int command=files_input(&input,gfx.height,&x,&y,&direction);
            if(app_action(command,x,y,direction,&gfx,&cursor,&screen,view,&settings,&animation)<0)break;
        } else if (input.left_pressed || input.enter_pressed) {
            int target = -1;

            if (screen == SCREEN_HOME) {
                target = smn_home_hit_test_view(
                    gfx.width, gfx.height,
                    cursor.x, cursor.y, view);

                if (target >= 0)
                    activate(target, &gfx, &cursor,
                             &screen, &view, &settings, &animation);
            } else {
                activate(-1, &gfx, &cursor,
                         &screen, &view, &settings, &animation);
            }
        }

        if(screen==SCREEN_UNLOCKING)continue;
        time_t minute = time(NULL) / 60;
        if (minute != last_minute) {
            last_minute = minute;
            if (is_app_screen(screen)) {
                if(app_action(SMN_APP_REFRESH,0,0,0,&gfx,&cursor,&screen,view,&settings,&animation)<0)break;
            } else if (screen == SCREEN_CONTROL || screen==SCREEN_TASKS) {
                if (render_screen(&gfx,&cursor,screen,view,&settings)<0)break;
            } else if (screen == SCREEN_HOME) {
                cursor_restore(&gfx,&cursor);
                int refresh = smn_home_refresh_status(&gfx,time(NULL));
                if (refresh == 1) {
                    if (render_screen(&gfx,&cursor,screen,view,&settings)<0)
                        break;
                } else if (refresh == 0) {
                    if (draw_guest_cursor(&settings)) {
                        cursor_capture(&gfx,&cursor);
                        cursor_draw(&gfx,&cursor);
                    }
                    if (smn_gfx_present_rect(&gfx,0,0,gfx.width,
                            smn_home_status_height(&gfx))<0)
                        break;
                } else {
                    break;
                }
            }
        }
    }

    cursor_restore(&gfx, &cursor);
    if(!gfx.kms)(void)submit_rows(&gfx,0,gfx.height);

    animation_destroy(&animation);
    smn_tasks_shutdown(&tasks);
    smn_task_view_destroy();
    smn_input_close(&input);
    smn_home_destroy();
    smn_gfx_destroy(&gfx);

    puts("SMN HOME PROCESS: stopped");
    return 0;
}
