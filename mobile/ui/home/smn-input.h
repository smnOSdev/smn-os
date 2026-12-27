#ifndef SMN_INPUT_H
#define SMN_INPUT_H

#define SMN_INPUT_MAX_DEVICES 16

typedef struct {
    int fd;
    char path[64];
} SMNInputDevice;

typedef struct {
    SMNInputDevice devices[SMN_INPUT_MAX_DEVICES];
    int device_count;

    int width;
    int height;
    int pointer_x;
    int pointer_y;

    int delta_x;
    int delta_y;

    int left_down;
    int left_pressed;

    int escape_pressed;
    int home_pressed;
    int enter_pressed;
} SMNInput;

int smn_input_open(SMNInput *input, int width, int height);
int smn_input_poll(SMNInput *input, int timeout_ms);
void smn_input_close(SMNInput *input);

#endif
