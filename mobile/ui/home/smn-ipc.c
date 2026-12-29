#define _POSIX_C_SOURCE 200809L
#include "smn-ipc.h"
#include <errno.h>
#include <poll.h>
#include <sys/socket.h>
#include <time.h>

static int64_t now_ms(void)
{
    struct timespec ts;
    if(clock_gettime(CLOCK_MONOTONIC,&ts)<0)return -1;
    return (int64_t)ts.tv_sec*1000+ts.tv_nsec/1000000;
}

int smn_ipc_send(int fd,const void *packet,size_t size)
{
    ssize_t n;
    do n=send(fd,packet,size,MSG_NOSIGNAL|MSG_DONTWAIT);
    while(n<0 && errno==EINTR);
    if(n<0)return -1;
    if((size_t)n!=size){errno=EPROTO;return -1;}
    return 0;
}

/* SOCK_SEQPACKET preserves boundaries. Truncated/oversized packets and
 * EOF are errors; a monotonic deadline survives signal interruptions. */
int smn_ipc_receive(int fd,void *packet,size_t size,int timeout_ms)
{
    int64_t deadline=timeout_ms<0?0:now_ms()+timeout_ms;
    for(;;){
        struct pollfd p={.fd=fd,.events=POLLIN};
        int remaining=-1;
        if(timeout_ms>=0){
            int64_t now=now_ms();
            if(now<0)return -1;
            int64_t left=deadline-now;
            remaining=left>0?(int)left:0;
        }
        int rc=poll(&p,1,remaining);
        if(rc<0 && errno==EINTR)continue;
        if(rc<0)return -1;
        if(!rc){errno=ETIMEDOUT;return -1;}
        if(!(p.revents&POLLIN)){errno=EPIPE;return -1;}
        ssize_t n=recv(fd,packet,size,MSG_TRUNC|MSG_DONTWAIT);
        if(n<0 && (errno==EINTR || errno==EAGAIN))continue;
        if(n<0)return -1;
        if(!n){errno=EPIPE;return -1;}
        if((size_t)n!=size){errno=EPROTO;return -1;}
        return 0;
    }
}

int smn_ipc_size(int width,int height,size_t *bytes)
{
    if(!bytes || width<240 || height<320 || width>4096 || height>4096)return -1;
    *bytes=(size_t)width*(size_t)height*sizeof(uint32_t);
    return 0;
}

int smn_ipc_preferences(int cursor,int opaque,int contrast)
{
    return (cursor==0 || cursor==1) && (opaque==0 || opaque==1) &&
           (contrast==0 || contrast==1);
}
