#define _POSIX_C_SOURCE 200809L
#include "smn-input.h"

#include <assert.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <unistd.h>

static void ev(int fd,unsigned short type,unsigned short code,int value)
{
    struct input_event e={0};
    e.type=type;e.code=code;e.value=value;
    assert(write(fd,&e,sizeof(e))==(ssize_t)sizeof(e));
}

int main(void)
{
    int fds[2];assert(pipe(fds)==0);
    assert(fcntl(fds[0],F_SETFL,O_NONBLOCK)==0);
    SMNInput in={0};
    in.device_count=1;in.width=536;in.height=960;
    SMNInputDevice *d=&in.devices[0];
    d->fd=fds[0];d->absolute=1;
    d->min_x=-10;d->max_x=1000;d->min_y=0;d->max_y=32767;
    ev(fds[1],EV_ABS,ABS_X,1000);
    ev(fds[1],EV_ABS,ABS_Y,32767);
    ev(fds[1],EV_KEY,BTN_LEFT,1);
    ev(fds[1],EV_SYN,SYN_REPORT,0);
    assert(smn_input_poll(&in,0)>0);
    assert(in.pointer_x==535 && in.pointer_y==959);
    assert(in.delta_x==535 && in.delta_y==959 && in.left_pressed);
    assert(in.press_x==535 && in.press_y==959 && !in.left_released);
    ev(fds[1],EV_ABS,ABS_X,-100);
    ev(fds[1],EV_ABS,ABS_Y,-1);
    ev(fds[1],EV_KEY,BTN_LEFT,0);
    ev(fds[1],EV_SYN,SYN_REPORT,0);
    assert(smn_input_poll(&in,0)>0);
    assert(in.pointer_x==0 && in.pointer_y==0 && !in.left_down);
    assert(in.left_released && in.release_x==0 && in.release_y==0);
    /* A partial absolute packet commits only on SYN_REPORT. */
    ev(fds[1],EV_ABS,ABS_X,1000);
    assert(smn_input_poll(&in,0)>0 && in.pointer_x==0);
    ev(fds[1],EV_SYN,SYN_REPORT,0);
    assert(smn_input_poll(&in,0)>0 && in.pointer_x==535);
    assert(smn_input_poll(&in,0)==0 && in.delta_x==0);
    d->absolute=0;
    ev(fds[1],EV_REL,REL_X,-115);
    ev(fds[1],EV_REL,REL_Y,100);
    ev(fds[1],EV_SYN,SYN_REPORT,0);
    assert(smn_input_poll(&in,0)>0);
    assert(in.pointer_x==420 && in.pointer_y==100);
    assert(in.delta_x==-115 && in.delta_y==100);
    /* Two pointer packets in one read must retain distinct positions. */
    ev(fds[1],EV_REL,REL_Y,780);
    ev(fds[1],EV_KEY,BTN_LEFT,1);
    ev(fds[1],EV_SYN,SYN_REPORT,0);
    ev(fds[1],EV_REL,REL_Y,-240);
    ev(fds[1],EV_KEY,BTN_LEFT,0);
    ev(fds[1],EV_SYN,SYN_REPORT,0);
    assert(smn_input_poll(&in,0)>0);
    assert(in.left_pressed && in.left_released && !in.left_down);
    assert(in.press_y==880 && in.release_y==640);
    /* Button state also commits at packet boundary. */
    ev(fds[1],EV_KEY,BTN_LEFT,1);
    assert(smn_input_poll(&in,0)>0 && !in.left_down && !in.left_pressed);
    ev(fds[1],EV_SYN,SYN_REPORT,0);
    assert(smn_input_poll(&in,0)>0 && in.left_down && in.left_pressed);
    ev(fds[1],EV_SYN,SYN_DROPPED,0);
    ev(fds[1],EV_REL,REL_Y,-100);
    ev(fds[1],EV_KEY,BTN_LEFT,0);
    ev(fds[1],EV_SYN,SYN_REPORT,0);
    assert(smn_input_poll(&in,0)>0);
    assert(in.pointer_cancelled && !in.left_down && !in.left_released);
    assert(in.pointer_y==640);
    ev(fds[1],EV_KEY,KEY_F2,1);
    ev(fds[1],EV_SYN,SYN_REPORT,0);
    assert(smn_input_poll(&in,0)>0 && in.lock_pressed);
    assert(smn_input_poll(&in,0)==0 && !in.lock_pressed);
    ev(fds[1],EV_REL,REL_WHEEL,-1);
    ev(fds[1],EV_SYN,SYN_REPORT,0);
    assert(smn_input_poll(&in,0)>0 && in.wheel_y==-1);
    assert(smn_input_poll(&in,0)==0 && !in.wheel_y);
    ev(fds[1],EV_KEY,KEY_F3,1);
    ev(fds[1],EV_SYN,SYN_REPORT,0);
    assert(smn_input_poll(&in,0)>0 && in.tasks_pressed);
    assert(smn_input_poll(&in,0)==0 && !in.tasks_pressed);
    int ipc[2];assert(pipe(ipc)==0);
    assert(write(ipc[1],"x",1)==1);
    assert(smn_input_poll_with_fds(&in,1000,ipc,1)>0 && !in.tasks_pressed && !in.left_pressed);
    close(ipc[0]);close(ipc[1]);
    close(fds[1]);smn_input_close(&in);
    puts("SMN INPUT ABSOLUTE AND RELATIVE TESTS PASSED");
    return 0;
}
