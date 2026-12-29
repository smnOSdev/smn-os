#define _POSIX_C_SOURCE 200809L
#include "smn-app-manager.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static void packet_test(void)
{
    int s[2];
    assert(socketpair(AF_UNIX,SOCK_SEQPACKET,0,s)==0);
    SMNAppReply reply={0},received;
    assert(smn_ipc_send(s[0],&reply,sizeof(reply))==0);
    assert(smn_ipc_receive(s[1],&received,sizeof(received),20)==0);
    assert(smn_ipc_send(s[0],&reply,4)==0);
    assert(smn_ipc_receive(s[1],&received,sizeof(received),20)<0 && errno==EPROTO);
    char oversized[sizeof(reply)+10]={0};
    assert(smn_ipc_send(s[0],oversized,sizeof(oversized))==0);
    assert(smn_ipc_receive(s[1],&received,sizeof(received),20)<0 && errno==EPROTO);
    assert(smn_ipc_receive(s[1],&received,sizeof(received),20)<0 && errno==ETIMEDOUT);
    close(s[0]);
    assert(smn_ipc_receive(s[1],&received,sizeof(received),20)<0);
    assert(smn_ipc_send(s[1],&reply,sizeof(reply))<0);
    close(s[1]);
    puts("SMN IPC: packet boundaries, timeout and disconnect tested");
}
static void reaped(pid_t pid)
{
    assert(waitpid(pid,NULL,WNOHANG)<0 && errno==ECHILD);
}
static void check_worker(pid_t pid,const char *name)
{
    char path[100],target[4096];
    snprintf(path,sizeof(path),"/proc/%ld/exe",(long)pid);
    ssize_t n=readlink(path,target,sizeof(target)-1);
    assert(n>0);
    target[n]=0;
    assert(strstr(target,name));
}
static int64_t now_ms(void)
{
    struct timespec ts;assert(clock_gettime(CLOCK_MONOTONIC,&ts)==0);
    return (int64_t)ts.tv_sec*1000+ts.tv_nsec/1000000;
}
static int await(SMNAppManager *app,SMNSettingsState *settings)
{
    int64_t end=now_ms()+8000;
    while(now_ms()<end){
        int r=smn_app_pump(app,settings);
        if(r!=SMN_APP_IDLE)return r;
        struct pollfd p={.fd=app->socket,.events=POLLIN};
        (void)poll(&p,1,20);
    }
    assert(!"worker response timeout in test");return SMN_APP_ERROR;
}
static void close_task(SMNAppManager *m,SMNSettingsState *s)
{
    pid_t pid=m->pid;
    int64_t start=now_ms();
    smn_app_stop(m);assert(now_ms()-start<500);
    assert(!smn_app_alive(m));
    assert(await(m,s)==SMN_APP_STOPPED);
    assert(!m->pid && !m->pixels && !m->snapshot);
    reaped(pid);
}
int main(void)
{
    packet_test();
    SMNTaskManager tasks={0};
    SMNAppManager *files=smn_task_get(&tasks,SMN_APP_FILES);
    SMNAppManager *set=smn_task_get(&tasks,SMN_APP_SETTINGS);
    SMNSettingsState settings={.show_cursor=1};
    SMNGfx g={.fd=-1,.width=536,.height=960};
    size_t bytes;assert(smn_ipc_size(g.width,g.height,&bytes)==0);
    g.canvas=calloc(1,bytes);
    uint32_t *copy=malloc(bytes);assert(g.canvas && copy);
    assert(smn_task_open(&tasks,99,g.width,g.height,&settings)<0);
    assert(smn_task_open(&tasks,SMN_APP_FILES,0,g.height,&settings)<0);
    int sentinel=open("/dev/null",O_RDONLY);assert(sentinel>=3);
    int high=fcntl(sentinel,F_DUPFD,80);assert(high>=80);close(sentinel);
    assert(smn_task_open(&tasks,SMN_APP_FILES,g.width,g.height,&settings)==0);
    pid_t first=files->pid;
    assert(first>0 && first!=getpid() && files->pending);
    assert(await(files,&settings)==SMN_APP_FRAME);
    check_worker(first,"smn-files-app");
    char path[100];snprintf(path,sizeof(path),"/proc/%ld/fd/%d",(long)first,high);
    assert(access(path,F_OK)<0);close(high);
    assert(smn_app_copy(files,SMN_APP_FILES,&g)==0);
    memcpy(copy,g.canvas,bytes);
    assert(smn_app_copy(files,SMN_APP_SETTINGS,&g)<0);
    assert(smn_app_request(files,SMN_APP_TAP,-1,-1,0,&settings)==1);
    assert(await(files,&settings)==SMN_APP_NONE);
    assert(smn_app_request(files,SMN_APP_BACK,0,0,0,&settings)==1);
    assert(await(files,&settings)==SMN_APP_HOME);
    assert(smn_app_alive(files) && files->pid==first);
    /* Background Files and start Settings, retaining separate PIDs. */
    assert(smn_task_open(&tasks,SMN_APP_SETTINGS,g.width,g.height,&settings)==0);
    assert(await(set,&settings)==SMN_APP_FRAME);
    pid_t second=set->pid;assert(second>0 && second!=first);
    check_worker(second,"smn-settings-app");
    int fds[SMN_TASK_CAPACITY];assert(smn_tasks_fds(&tasks,fds)==2);
    assert(smn_app_copy(set,SMN_APP_SETTINGS,&g)==0);
    assert(memcmp(copy,g.canvas,bytes)!=0);
    assert(smn_app_request(set,SMN_APP_TAP,100,g.height*22/100+g.height/10+10,0,&settings)==1);
    assert(await(set,&settings)==SMN_APP_FRAME);
    assert(smn_app_request(set,SMN_APP_TAP,100,g.height*25/100+g.height/10+20,0,&settings)==1);
    assert(await(set,&settings)==SMN_APP_FRAME && settings.reduce_transparency==1);
    assert(smn_app_copy(set,SMN_APP_SETTINGS,&g)==0);
    memcpy(copy,g.canvas,bytes);
    assert(smn_task_open(&tasks,SMN_APP_FILES,g.width,g.height,&settings)==0 && files->pid==first);
    assert(await(files,&settings)==SMN_APP_FRAME);
    assert(smn_task_open(&tasks,SMN_APP_SETTINGS,g.width,g.height,&settings)==0 && set->pid==second);
    assert(await(set,&settings)==SMN_APP_FRAME);
    assert(smn_app_copy(set,SMN_APP_SETTINGS,&g)==0 && !memcmp(copy,g.canvas,bytes));
    puts("SMN TASKS: two live executables; retained Settings page and PIDs verified");
    /* An unrelated change by the shell during an in-flight Settings
       request must survive the delayed reply. */
    assert(kill(second,SIGSTOP)==0);
    int stop_status;
    assert(waitpid(second,&stop_status,WUNTRACED)==second && WIFSTOPPED(stop_status));
    assert(smn_app_request(set,SMN_APP_TAP,100,g.height*25/100+5,0,&settings)==1);
    settings.high_contrast=1;
    assert(kill(second,SIGCONT)==0);
    assert(await(set,&settings)==SMN_APP_FRAME);
    assert(settings.show_cursor==0 && settings.high_contrast==1);
    puts("SMN IPC: stale Settings reply preserves a newer shell preference");
    /* Pause one worker deliberately: its request remains outstanding but
       another app launches/responds and cached snapshots remain stable. */
    assert(kill(files->pid,SIGSTOP)==0);
    int status;assert(waitpid(files->pid,&status,WUNTRACED)==first && WIFSTOPPED(status));
    int64_t start=now_ms();
    assert(smn_app_request(files,SMN_APP_REFRESH,0,0,0,&settings)==1);
    assert(smn_app_request(files,SMN_APP_TAP,9,9,0,&settings)==0);
    assert(smn_app_pump(files,&settings)==SMN_APP_IDLE);
    assert(now_ms()-start<500 && files->pending);
    assert(smn_app_copy(files,SMN_APP_FILES,&g)==0);
    assert(smn_app_request(set,SMN_APP_REFRESH,0,0,0,&settings)==1);
    assert(await(set,&settings)==SMN_APP_FRAME && files->pending);
    assert(now_ms()-start<3500);
    assert(smn_app_copy(files,SMN_APP_FILES,&g)==0);
    assert(await(files,&settings)==SMN_APP_ERROR);
    assert(files->stopping && smn_app_alive(set));
    assert(await(files,&settings)==SMN_APP_STOPPED);reaped(first);
    assert(smn_task_open(&tasks,SMN_APP_FILES,g.width,g.height,&settings)==0);
    assert(await(files,&settings)==SMN_APP_FRAME);
    pid_t third=files->pid;
    assert(kill(set->pid,SIGKILL)==0);
    int event=await(set,&settings);
    assert(event==SMN_APP_ERROR && smn_app_alive(files));
    if(set->pid>0)assert(await(set,&settings)==SMN_APP_STOPPED);
    reaped(second);
    close_task(files,&settings);reaped(third);
    /* Shutdown reaps retained idle tasks. */
    assert(smn_task_open(&tasks,SMN_APP_SETTINGS,g.width,g.height,&settings)==0);
    assert(await(set,&settings)==SMN_APP_FRAME);
    pid_t last=set->pid;
    smn_tasks_shutdown(&tasks);
    assert(!set->pid && !files->pid);reaped(last);
    free(copy);free(g.canvas);
    puts("SMN ASYNC IPC + TASK MANAGER TESTS PASSED: nonblocking requests, background, timeout, crash and relaunch");
    return 0;
}
