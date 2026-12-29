#ifndef SMN_INPUT_H
#define SMN_INPUT_H

#include <stddef.h>

#define SMN_INPUT_MAX_DEVICES 16

typedef struct {
    int fd;
    char path[64];
    int absolute;
    int min_x, max_x, min_y, max_y;
    int abs_x, abs_y, abs_pending;
    int press_pending, release_pending, dropped;
} SMNInputDevice;

typedef struct {
    SMNInputDevice devices[SMN_INPUT_MAX_DEVICES];
    int device_count;
    int absolute_count;

    int width;
    int height;
    int pointer_x;
    int pointer_y;

    int delta_x;
    int delta_y;
    int wheel_y;

    int left_down;
    int left_pressed;
    int left_released;
    int press_x, press_y, release_x, release_y;
    int pointer_cancelled;
    int lock_pressed;
    int tasks_pressed;

    int escape_pressed;
    int home_pressed;
    int enter_pressed;
} SMNInput;

int smn_input_open(SMNInput *input, int width, int height);
int smn_input_poll(SMNInput *input, int timeout_ms);
/* Extra IPC fds wake the same poll as input; the caller services them. */
int smn_input_poll_with_fds(SMNInput *input,int timeout_ms,const int *extra,size_t count);
void smn_input_close(SMNInput *input);

#endif
