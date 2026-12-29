#define _POSIX_C_SOURCE 200809L
#include "smn-ipc.h"
#include "smn-settings.h"
#ifdef SMN_WORKER_FILES
#include "smn-files.h"
#include "smn-home.h"
#define APP_ID SMN_APP_FILES
#define APP_NAME "Files"
#else
#define APP_ID SMN_APP_SETTINGS
#define APP_NAME "Settings"
#endif
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <time.h>

static int descriptor(const char *s)
{
    char *end;
    errno=0;
    long value=strtol(s,&end,10);
    return errno || end==s || *end || value<3 || value>INT_MAX?-1:(int)value;
}
static int valid(const SMNAppRequest *q,uint32_t sequence)
{
    return q->magic==SMN_IPC_MAGIC && q->version==SMN_IPC_VERSION &&
           q->sequence==sequence && q->app==APP_ID &&
           smn_ipc_preferences(q->show_cursor,q->reduce_transparency,q->high_contrast);
}
int main(int argc,char **argv)
{
    if(argc!=3)return 2;
    int sock=descriptor(argv[1]),mem=descriptor(argv[2]);
    if(sock<0 || mem<0 || sock==mem)return 2;
    size_t bytes;
    SMNAppRequest q;
    if(smn_ipc_receive(sock,&q,sizeof(q),-1)<0 || !valid(&q,1) ||
       q.command!=SMN_APP_INIT || smn_ipc_size(q.width,q.height,&bytes)<0)return 2;
    struct stat st;
    if(fstat(mem,&st)<0 || st.st_size!=(off_t)bytes)return 2;
    void *pixels=mmap(NULL,bytes,PROT_READ|PROT_WRITE,MAP_SHARED,mem,0);
    close(mem);
    if(pixels==MAP_FAILED)return 2;
    /* RAM rendering only. No framebuffer, KMS device or input device. */
    SMNGfx g={.fd=-1,.width=q.width,.height=q.height,.canvas=pixels};
    smn_gfx_reset_clip(&g);
    SMNSettingsState preferences={.page=SMN_SETTINGS_MAIN};
#ifdef SMN_WORKER_FILES
    SMNFiles files={0};
    int prepared=smn_home_prepare_app(&g);
    if(prepared==0)(void)smn_files_open_storage(&files);
#else
    int prepared=0;
#endif
    printf("SMN APP: %s worker PID=%ld\n",APP_NAME,(long)getpid());
    fflush(stdout);
    int status=0;
    uint32_t sequence=1;
    for(;;){
        if(!valid(&q,sequence) || q.width!=g.width || q.height!=g.height ||
           (sequence==1?q.command!=SMN_APP_INIT:
            q.command<SMN_APP_TAP || q.command>SMN_APP_QUIT)){
            status=2;break;
        }
        preferences.show_cursor=q.show_cursor;
        preferences.reduce_transparency=q.reduce_transparency;
        preferences.high_contrast=q.high_contrast;
        int result=SMN_APP_NONE;
        if(prepared<0)result=SMN_APP_ERROR;
        else if(q.command==SMN_APP_INIT || q.command==SMN_APP_REFRESH)
            result=SMN_APP_FRAME;
        else if(q.command==SMN_APP_QUIT)break;
        else{
#ifdef SMN_WORKER_FILES
            int action=SMN_FILES_NONE;
            if(q.command==SMN_APP_TAP)
                action=smn_files_tap(&files,g.width,g.height,q.x,q.y);
            else if(q.command==SMN_APP_BACK)action=smn_files_back(&files);
            else if(q.command==SMN_APP_SCROLL && (q.direction==1 || q.direction==-1))
                action=smn_files_page(&files,g.width,g.height,q.direction);
            result=action==SMN_FILES_HOME?SMN_APP_HOME:
                   action==SMN_FILES_REDRAW?SMN_APP_FRAME:SMN_APP_NONE;
#else
            int action=SMN_SETTINGS_NO_CHANGE;
            if(q.command==SMN_APP_TAP && q.x>=0 && q.x<g.width && q.y>=0 && q.y<g.height)
                action=smn_settings_handle_tap(&preferences,g.width,g.height,q.x,q.y);
            else if(q.command==SMN_APP_BACK)action=SMN_SETTINGS_HOME;
            result=action==SMN_SETTINGS_HOME?SMN_APP_HOME:
                   action==SMN_SETTINGS_REDRAW?SMN_APP_FRAME:SMN_APP_NONE;
#endif
        }
        if(result==SMN_APP_FRAME){
            smn_gfx_reset_clip(&g);
#ifdef SMN_WORKER_FILES
            if(smn_files_render(&g,&files,&preferences,time(NULL))<0)result=SMN_APP_ERROR;
#else
            if(smn_settings_render(&g,&preferences)<0)result=SMN_APP_ERROR;
#endif
        }
        SMNAppReply reply={.magic=SMN_IPC_MAGIC,.version=SMN_IPC_VERSION,
            .sequence=q.sequence,.app=APP_ID,.result=result,
            .show_cursor=preferences.show_cursor,
            .reduce_transparency=preferences.reduce_transparency,
            .high_contrast=preferences.high_contrast};
        if(smn_ipc_send(sock,&reply,sizeof(reply))<0)break;
        if(result==SMN_APP_ERROR){status=1;break;}
        ++sequence;
        if(smn_ipc_receive(sock,&q,sizeof(q),-1)<0)break;
    }
#ifdef SMN_WORKER_FILES
    smn_files_close(&files);smn_files_release_fonts();smn_home_destroy();
#else
    smn_settings_release_fonts();
#endif
    munmap(pixels,bytes);close(sock);
    return status;
}
