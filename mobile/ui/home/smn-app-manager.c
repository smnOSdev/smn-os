#define _GNU_SOURCE
#include "smn-app-manager.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum { IPC_TIMEOUT_MS=3500 };
static const char *app_binary(int app)
{
    switch(app){
    case SMN_APP_FILES:return "smn-files-app";
    case SMN_APP_SETTINGS:return "smn-settings-app";
    default:return NULL;
    }
}
const char *smn_app_name(int app)
{
    return app==SMN_APP_FILES?"Files":app==SMN_APP_SETTINGS?"Settings":"Unknown";
}
static int worker_path(int app,char *path,size_t cap)
{
    const char *name=app_binary(app);
    if(!name)return -1;
    ssize_t n=readlink("/proc/self/exe",path,cap-1);
    if(n<=0 || (size_t)n>=cap-1)return -1;
    path[n]=0;
    char *slash=strrchr(path,'/');
    if(!slash || (size_t)(slash+1-path)+strlen(name)>=cap)return -1;
    strcpy(slash+1,name);
    return 0;
}
/* Home is single-threaded. Close inherited DRM, input and other handles
 * before exec: workers receive only the message socket and their memfd. */
static int isolate_fds(int socket,int mem)
{
    DIR *dir=opendir("/proc/self/fd");
    if(!dir)return -1;
    int directory=dirfd(dir);
    struct dirent *entry;
    while((entry=readdir(dir))){
        char *end;
        long fd=strtol(entry->d_name,&end,10);
        if(*end || fd<3 || fd>INT_MAX || fd==socket || fd==mem || fd==directory)continue;
        close((int)fd);
    }
    closedir(dir);
    return fcntl(socket,F_SETFD,0)<0 || fcntl(mem,F_SETFD,0)<0?-1:0;
}
static int64_t now_ms(void)
{
    struct timespec ts;
    if(clock_gettime(CLOCK_MONOTONIC,&ts)<0)return -1;
    return (int64_t)ts.tv_sec*1000+ts.tv_nsec/1000000;
}
static void clear(SMNAppManager *m)
{
    if(m->pid>0 && m->socket>=0)close(m->socket);
    if(m->pixels)munmap((void *)m->pixels,m->bytes);
    free(m->snapshot);
    memset(m,0,sizeof(*m));
    m->socket=-1;
}

/* A stop is itself asynchronous: EOF first, then kill after a short grace
 * period. The normal event pump reaps the child; no UI thread waitpid(0). */
void smn_app_stop(SMNAppManager *m)
{
    if(!m || m->pid<=0 || m->stopping)return;
    if(m->socket>=0){close(m->socket);m->socket=-1;}
    m->pending=0;m->stopping=1;m->deadline=now_ms()+150;
    m->dirty=0;
    printf("SMN TASK: closing %s PID=%ld\n",smn_app_name(m->app),(long)m->pid);
}

int smn_app_alive(const SMNAppManager *m)
{
    return m && m->pid>0 && !m->stopping;
}

static int send_request(SMNAppManager *m,int command,int x,int y,int direction,
                         const SMNSettingsState *settings)
{
    if(!smn_app_alive(m) || !settings)return -1;
    if(m->pending)return 0;
    if(!smn_ipc_preferences(settings->show_cursor,settings->reduce_transparency,
                            settings->high_contrast))return -1;
    SMNAppRequest request={
        .magic=SMN_IPC_MAGIC,.version=SMN_IPC_VERSION,.sequence=++m->sequence,
        .app=(uint32_t)m->app,.command=(uint32_t)command,
        .width=m->width,.height=m->height,.x=x,.y=y,.direction=direction,
        .show_cursor=settings->show_cursor,.reduce_transparency=settings->reduce_transparency,
        .high_contrast=settings->high_contrast
    };
    if(smn_ipc_send(m->socket,&request,sizeof(request))<0){
        fprintf(stderr,"SMN IPC: %s send: %s\n",smn_app_name(m->app),strerror(errno));
        smn_app_stop(m);return -1;
    }
    m->sent=request;m->pending=1;m->deadline=now_ms()+IPC_TIMEOUT_MS;
    return 1;
}
int smn_app_request(SMNAppManager *m,int command,int x,int y,int direction,
                    const SMNSettingsState *settings)
{
    if(command<SMN_APP_TAP || command>SMN_APP_REFRESH)return -1;
    return send_request(m,command,x,y,direction,settings);
}

int smn_app_pump(SMNAppManager *m,SMNSettingsState *settings)
{
    if(!m || m->pid<=0)return SMN_APP_IDLE;
    int status;
    pid_t rc=waitpid(m->pid,&status,WNOHANG);
    if(rc==m->pid || (rc<0 && errno==ECHILD)){
        int event=m->stopping?SMN_APP_STOPPED:SMN_APP_ERROR;
        printf("SMN TASK: %s PID=%ld %s\n",smn_app_name(m->app),(long)m->pid,
               m->stopping?"closed":"exited unexpectedly");
        clear(m);return event;
    }
    if(rc<0 && errno!=EINTR){smn_app_stop(m);return SMN_APP_ERROR;}
    int64_t now=now_ms();
    if(m->stopping){
        if(!m->killed && (now<0 || now>=m->deadline)){
            (void)kill(m->pid,SIGKILL);m->killed=1;
        }
        return SMN_APP_IDLE;
    }
    SMNAppReply reply;
    ssize_t n=recv(m->socket,&reply,sizeof(reply),MSG_DONTWAIT|MSG_TRUNC);
    if(n<0 && (errno==EINTR || errno==EAGAIN || errno==EWOULDBLOCK)){
        if(!m->pending || (now>=0 && now<m->deadline))return SMN_APP_IDLE;
        fprintf(stderr,"SMN IPC: %s timed out (UI remained responsive)\n",smn_app_name(m->app));
        smn_app_stop(m);return SMN_APP_ERROR;
    }
    if(n!=(ssize_t)sizeof(reply) || !m->pending ||
       reply.magic!=SMN_IPC_MAGIC || reply.version!=SMN_IPC_VERSION ||
       reply.sequence!=m->sent.sequence || reply.app!=m->sent.app ||
       reply.result<SMN_APP_ERROR || reply.result>SMN_APP_HOME ||
       !smn_ipc_preferences(reply.show_cursor,reply.reduce_transparency,
                            reply.high_contrast) ||
       (m->sent.command==SMN_APP_INIT && reply.result!=SMN_APP_FRAME) ||
       reply.result==SMN_APP_ERROR){
        fprintf(stderr,"SMN IPC: %s disconnected or invalid reply\n",smn_app_name(m->app));
        smn_app_stop(m);return SMN_APP_ERROR;
    }
    m->pending=0;
    if(reply.result==SMN_APP_FRAME){
        /* The worker may overwrite the memfd during its next request.
           Never use it directly for task thumbnails or animation targets. */
        memcpy(m->snapshot,m->pixels,m->bytes);
        m->frame_valid=1;m->dirty=1;
        m->frame_preferences=(SMNSettingsState){.show_cursor=reply.show_cursor,
            .reduce_transparency=reply.reduce_transparency,.high_contrast=reply.high_contrast};
        if(m->sent.command==SMN_APP_INIT)
            printf("SMN IPC: %s connected, protocol=%u, async surface=%zu bytes\n",
                   smn_app_name(m->app),SMN_IPC_VERSION,m->bytes);
    }
    if(settings && m->app==SMN_APP_SETTINGS){
        /* Only apply fields explicitly changed by the worker. If Home
           changed a field while its request was in flight, Home wins. */
        if(reply.show_cursor!=m->sent.show_cursor && settings->show_cursor==m->sent.show_cursor)
            settings->show_cursor=reply.show_cursor;
        if(reply.reduce_transparency!=m->sent.reduce_transparency &&
           settings->reduce_transparency==m->sent.reduce_transparency)
            settings->reduce_transparency=reply.reduce_transparency;
        if(reply.high_contrast!=m->sent.high_contrast && settings->high_contrast==m->sent.high_contrast)
            settings->high_contrast=reply.high_contrast;
    }
    return reply.result;
}

int smn_app_start(SMNAppManager *m,int app,int width,int height,const SMNSettingsState *settings)
{
    size_t bytes;
    char path[PATH_MAX],sockarg[32],memarg[32];
    if(!m || !settings || !smn_ipc_preferences(settings->show_cursor,
        settings->reduce_transparency,settings->high_contrast) ||
       smn_ipc_size(width,height,&bytes)<0 || worker_path(app,path,sizeof(path))<0)return -1;
    if(m->pid>0)return -1;
    int pair[2];
    if(socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,pair)<0)return -1;
    int fd=memfd_create("smn-app-surface",MFD_CLOEXEC|MFD_ALLOW_SEALING);
    if(fd<0){close(pair[0]);close(pair[1]);return -1;}
    if(ftruncate(fd,(off_t)bytes)<0 ||
       fcntl(fd,F_ADD_SEALS,F_SEAL_SHRINK|F_SEAL_GROW|F_SEAL_SEAL)<0){
        close(fd);close(pair[0]);close(pair[1]);return -1;
    }
    void *pixels=mmap(NULL,bytes,PROT_READ,MAP_SHARED,fd,0);
    if(pixels==MAP_FAILED){close(fd);close(pair[0]);close(pair[1]);return -1;}
    uint32_t *snapshot=malloc(bytes);
    if(!snapshot){munmap(pixels,bytes);close(fd);close(pair[0]);close(pair[1]);return -1;}
    snprintf(sockarg,sizeof(sockarg),"%d",pair[1]);
    snprintf(memarg,sizeof(memarg),"%d",fd);
    pid_t parent=getpid(),pid=fork();
    if(pid==0){
        if(prctl(PR_SET_PDEATHSIG,SIGKILL)<0 || getppid()!=parent ||
           isolate_fds(pair[1],fd)<0)_exit(126);
        execl(path,app_binary(app),sockarg,memarg,(char *)NULL);
        _exit(127);
    }
    close(pair[1]);close(fd);
    if(pid<0){close(pair[0]);munmap(pixels,bytes);free(snapshot);return -1;}
    *m=(SMNAppManager){.pid=pid,.socket=pair[0],.app=app,.width=width,.height=height,
                        .pixels=pixels,.snapshot=snapshot,.bytes=bytes};
    printf("SMN APP MANAGER: starting %s PID=%ld\n",smn_app_name(app),(long)pid);
    if(send_request(m,SMN_APP_INIT,0,0,0,settings)!=1){
        smn_app_stop(m);return -1;
    }
    return 0;
}

int smn_app_copy(const SMNAppManager *m,int app,SMNGfx *g)
{
    if(!smn_app_alive(m) || !g || !g->canvas || !m->frame_valid ||
       m->app!=app || m->width!=g->width || m->height!=g->height)return -1;
    memcpy(g->canvas,m->snapshot,m->bytes);
    smn_gfx_reset_clip(g);
    return 0;
}
SMNAppManager *smn_task_get(SMNTaskManager *t,int app)
{
    return t && app>=1 && app<=SMN_TASK_CAPACITY?&t->slots[app-1]:NULL;
}
const SMNAppManager *smn_task_peek(const SMNTaskManager *t,int app)
{
    return t && app>=1 && app<=SMN_TASK_CAPACITY?&t->slots[app-1]:NULL;
}
int smn_task_open(SMNTaskManager *t,int app,int width,int height,const SMNSettingsState *settings)
{
    SMNAppManager *m=smn_task_get(t,app);
    if(!m || m->stopping)return -1;
    if(m->pid<=0){
        if(smn_app_start(m,app,width,height,settings)<0)return -1;
    }else{
        if(m->width!=width || m->height!=height)return -1;
        printf("SMN TASK: resumed %s PID=%ld\n",smn_app_name(app),(long)m->pid);
        if(!m->pending && smn_app_request(m,SMN_APP_REFRESH,0,0,0,settings)<0)return -1;
    }
    m->last_used=++t->use_counter;
    return 0;
}
int smn_tasks_fds(const SMNTaskManager *t,int fds[SMN_TASK_CAPACITY])
{
    int count=0;
    for(int i=0;i<SMN_TASK_CAPACITY;i++)
        if(smn_app_alive(&t->slots[i]))fds[count++]=t->slots[i].socket;
    return count;
}
int smn_tasks_timeout(const SMNTaskManager *t,int timeout)
{
    int64_t now=now_ms();
    for(int i=0;i<SMN_TASK_CAPACITY;i++){
        const SMNAppManager *m=&t->slots[i];
        if(m->pid<=0)continue;
        /* Idle sockets wake the shared poll on HUP or replies. Only
           cap the wait for a real deadline or a child being reaped. */
        if(m->stopping && timeout>20)timeout=20;
        else if(m->pending){
            int64_t left=m->deadline-now;
            if(left<timeout)timeout=left>0?(int)left:0;
        }
    }
    return timeout;
}
void smn_tasks_shutdown(SMNTaskManager *t)
{
    /* Only at shell exit; never called during a screen transition. */
    for(int i=0;i<SMN_TASK_CAPACITY;i++)smn_app_stop(&t->slots[i]);
    struct timespec pause={0,10000000L};
    for(int tick=0;tick<25;tick++){
        int any=0;
        for(int i=0;i<SMN_TASK_CAPACITY;i++){
            (void)smn_app_pump(&t->slots[i],NULL);
            if(t->slots[i].pid>0)any=1;
        }
        if(!any)return;
        nanosleep(&pause,NULL);
    }
    for(int i=0;i<SMN_TASK_CAPACITY;i++){
        SMNAppManager *m=&t->slots[i];
        if(m->pid>0){
            (void)kill(m->pid,SIGKILL);
            /* Parent-death signal is final fallback if a kernel I/O
               wait prevents prompt reaping after SIGKILL. */
            (void)waitpid(m->pid,NULL,WNOHANG);clear(m);
        }
    }
}
