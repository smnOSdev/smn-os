/* Same app state machine with the validated fake KMS device. */
#define SMN_KMS_NO_MAIN
#include "../../../graphics/engine/tests/kms_test.c"
#define main smn_device_main
#include "../main.c"
#undef main
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

static void finish_transition(SMNGfx *g,SMNCursor *cursor,SMNScreen *screen,
                              SMNHomeView view,SMNSettingsState *settings,
                              SMNUnlockAnimation *animation)
{
    assert(*screen==SCREEN_UNLOCKING && animation->home && animation->origin);
    size_t n=(size_t)g->width*(size_t)g->height;
    uint32_t *target=malloc(n*4);
    assert(target);
    memcpy(target,animation->home,n*4);
    SMNScreen final=animation->destination;
    int ticks=animation->ticks;
    uint64_t start=g->completed_flips;
    SMNInput input={.pointer_x=100,.pointer_y=100};
    /* Every simulated deadline should produce a coherent complete image. */
    for(int t=1;t<=ticks;t++){
        int elapsed=((t-1)*1000+animation->rate-1)/animation->rate;
        animation->started_ms=monotonic_ms()-elapsed;
        assert(animate_unlock(g,cursor,screen,&input,settings,animation)==0);
        check_visible(g);
    }
    assert(*screen==final && g->completed_flips-start==(uint64_t)ticks);
    assert(!memcmp(target,g->canvas,n*4));
    free(target);
    (void)view;
}

int main(void)
{
    SMNGfx g={.fd=-1};
    assert(setenv("SMN_KMS_REFRESH","90",1)==0);
    assert(smn_kms_init(&g)==0);
    SMNCursor cursor={0};
    SMNSettingsState settings={0};
    SMNHomeView view=SMN_HOME_PERSONAL;
    SMNScreen screen=SCREEN_LOCK;
    SMNUnlockAnimation animation={0};
    assert(render_screen(&g,&cursor,screen,view,&settings)==0);
    check_visible(&g);
    assert(warm_home(&g,&settings)==0);
    assert(begin_unlock(&g,&cursor,&screen,&view,&settings,&animation)==0);
    assert(animation.rate==90 && animation.ticks==23);
    finish_transition(&g,&cursor,&screen,view,&settings,&animation);
    assert(screen==SCREEN_HOME);
    SMNHomeView previous=view;
    view=SMN_HOME_SIMPLE;
    assert(begin_transition(&g,&cursor,&screen,view,&settings,&animation,0,
                            SCREEN_HOME,previous)==0);
    assert(animation.wallpaper);
    finish_transition(&g,&cursor,&screen,view,&settings,&animation);
    previous=view;view=SMN_HOME_PERSONAL;
    assert(begin_transition(&g,&cursor,&screen,view,&settings,&animation,0,
                            SCREEN_HOME,previous)==0);
    finish_transition(&g,&cursor,&screen,view,&settings,&animation);
    /* Cold launch displays an opening screen immediately. */
    activate(6,&g,&cursor,&screen,&view,&settings,&animation);
    assert(screen==SCREEN_FILES);
    SMNAppManager *files=smn_task_get(&tasks,SMN_APP_FILES);
    SMNAppManager *set=smn_task_get(&tasks,SMN_APP_SETTINGS);
    assert(files->pid>0 && files->pending);
    struct timespec delay={0,10000000L};
    int64_t deadline=monotonic_ms()+5000;
    while(files->pending && monotonic_ms()<deadline){
        assert(service_tasks(&g,&cursor,&screen,view,&settings,&animation)==0);
        nanosleep(&delay,NULL);
    }
    assert(screen==SCREEN_FILES && files->frame_valid);check_visible(&g);
    SMNInput release={.left_released=1,.release_x=100,.release_y=400};
    int x=0,y=0,direction=0;
    assert(files_input(&release,g.height,&x,&y,&direction)==0);
    pid_t first=files->pid;
    assert(return_from_app(&g,&cursor,&screen,view,&settings,&animation,0)==0);
    finish_transition(&g,&cursor,&screen,view,&settings,&animation);
    assert(screen==SCREEN_HOME && files->pid==first);
    activate(7,&g,&cursor,&screen,&view,&settings,&animation);
    assert(screen==SCREEN_SETTINGS && set->pid>0 && files->pid==first);
    deadline=monotonic_ms()+5000;
    while(set->pending && monotonic_ms()<deadline){
        assert(service_tasks(&g,&cursor,&screen,view,&settings,&animation)==0);
        nanosleep(&delay,NULL);
    }
    assert(screen==SCREEN_SETTINGS && set->frame_valid);
    assert(navigate(&g,&cursor,&screen,view,&settings,&animation,SCREEN_TASKS)==0);
    finish_transition(&g,&cursor,&screen,view,&settings,&animation);
    assert(screen==SCREEN_TASKS);check_visible(&g);
    assert(smn_task_view_hit(&tasks,g.width,g.height,120,400)==SMN_APP_SETTINGS);
    assert(smn_task_view_hit(&tasks,g.width,g.height,390,400)==SMN_APP_FILES);
    /* Optional real preview: only on host and only with explicit path. */
    const char *preview=getenv("SMN_TASK_TEST_PREVIEW");
    if(preview){
        FILE *out=fopen(preview,"wb");assert(out);
        fprintf(out,"P6\n%d %d\n255\n",g.width,g.height);
        for(size_t i=0;i<(size_t)g.width*(size_t)g.height;i++){
            uint32_t c=g.canvas[i];unsigned char rgb[3]={(unsigned char)(c>>16),(unsigned char)(c>>8),(unsigned char)c};
            assert(fwrite(rgb,1,3,out)==3);
        }
        fclose(out);
    }
    cursor.x=390;cursor.y=400;
    activate(-1,&g,&cursor,&screen,&view,&settings,&animation);
    assert(animation.destination==SCREEN_FILES && files->pid==first);
    finish_transition(&g,&cursor,&screen,view,&settings,&animation);
    /* Freeze active worker and queue a request, then leave it without
       waiting. Other task remains live and KMS renders coherent frames. */
    deadline=monotonic_ms()+5000;
    while(files->pending && monotonic_ms()<deadline){
        assert(service_tasks(&g,&cursor,&screen,view,&settings,&animation)==0);
        nanosleep(&delay,NULL);
    }
    assert(!files->pending);
    assert(kill(first,SIGSTOP)==0);
    int status;assert(waitpid(first,&status,WUNTRACED)==first && WIFSTOPPED(status));
    int64_t start=monotonic_ms();
    if(!files->pending)assert(app_action(SMN_APP_REFRESH,0,0,0,&g,&cursor,&screen,view,&settings,&animation)==0);
    assert(files->pending);
    assert(navigate(&g,&cursor,&screen,view,&settings,&animation,SCREEN_TASKS)==0);
    finish_transition(&g,&cursor,&screen,view,&settings,&animation);
    assert(screen==SCREEN_TASKS && monotonic_ms()-start<3500);
    /* Settings is still resumable while Files cannot answer. */
    cursor.x=390;cursor.y=400;
    assert(smn_task_view_hit(&tasks,g.width,g.height,cursor.x,cursor.y)==SMN_APP_SETTINGS);
    activate(-1,&g,&cursor,&screen,&view,&settings,&animation);
    assert(animation.destination==SCREEN_SETTINGS);
    finish_transition(&g,&cursor,&screen,view,&settings,&animation);
    assert(screen==SCREEN_SETTINGS && files->pending);
    assert(kill(set->pid,SIGKILL)==0);
    deadline=monotonic_ms()+2000;
    while(screen==SCREEN_SETTINGS && monotonic_ms()<deadline){
        assert(service_tasks(&g,&cursor,&screen,view,&settings,&animation)==0);
        nanosleep(&delay,NULL);
    }
    assert(screen==SCREEN_HOME && smn_app_alive(files));check_visible(&g);
    assert(navigate(&g,&cursor,&screen,view,&settings,&animation,SCREEN_TASKS)==0);
    finish_transition(&g,&cursor,&screen,view,&settings,&animation);
    assert(screen==SCREEN_TASKS);
    cursor.x=350;cursor.y=248; /* X on the sole centered card. */
    assert(smn_task_view_hit(&tasks,g.width,g.height,cursor.x,cursor.y)==-SMN_APP_FILES);
    activate(-1,&g,&cursor,&screen,&view,&settings,&animation);
    assert(!smn_app_alive(files) && screen==SCREEN_TASKS);check_visible(&g);
    smn_tasks_shutdown(&tasks);assert(!files->pid && !set->pid);
    SMNInput gesture={.left_pressed=1,.press_x=268,.press_y=945};
    assert(nav_input(&gesture,536,960)==-1);
    gesture.left_pressed=0;gesture.left_released=1;gesture.release_x=268;gesture.release_y=700;
    assert(nav_input(&gesture,536,960)==2);
    gesture.left_pressed=1;gesture.press_y=945;gesture.release_y=945;
    assert(nav_input(&gesture,536,960)==1);
    puts("SMN KMS TASK SESSION: background and frozen worker did not prevent task switching");
    screen=SCREEN_CONTROL;
    assert(begin_transition(&g,&cursor,&screen,view,&settings,&animation,0,
                            SCREEN_HOME,view)==0);
    assert(animation.wallpaper);
    finish_transition(&g,&cursor,&screen,view,&settings,&animation);
    assert(screen==SCREEN_CONTROL);
    screen=SCREEN_LOCK;
    assert(begin_transition(&g,&cursor,&screen,view,&settings,&animation,0,
                            SCREEN_CONTROL,view)==0);
    finish_transition(&g,&cursor,&screen,view,&settings,&animation);
    assert(screen==SCREEN_LOCK);
    smn_task_view_destroy();smn_home_destroy();smn_settings_release_fonts();smn_gfx_destroy(&g);
    puts("SMN KMS SESSION: all 23 scheduled steps at 90 Hz produced coherent frames");
    return 0;
}
