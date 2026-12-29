#define _POSIX_C_SOURCE 200809L

#include "smn-input.h"

#include <dirent.h>
#include <stdint.h>
#include <sys/ioctl.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SMN_INPUT_EVENT_BATCH 64

static int is_event_name(const char *name)
{
    if (strncmp(name, "event", 5) != 0 || name[5] == '\0')
        return 0;

    for (const char *p = name + 5; *p; ++p) {
        if (*p < '0' || *p > '9')
            return 0;
    }

    return 1;
}

static int absolute_coord(int value, int min, int max, int size)
{
    if (max <= min || size <= 1) return 0;
    if (value < min) value = min;
    if (value > max) value = max;
    int64_t range = (int64_t)max - min;
    return (int)(((int64_t)value - min) * (size - 1) / range);
}

static int offset_coord(int pos, int amount, int size)
{
    int64_t next = (int64_t)pos + amount;
    if (next < 0) return 0;
    if (next >= size) return size - 1;
    return (int)next;
}

static void process_event(SMNInput *input, SMNInputDevice *device,
                          const struct input_event *ev)
{
    /* Discard an incomplete evdev packet after queue overflow. */
    if (ev->type == EV_SYN && ev->code == SYN_DROPPED) {
        device->dropped = 1;
        device->press_pending = device->release_pending = 0;
        device->abs_pending = 0;
        input->left_down = input->left_pressed = input->left_released = 0;
        input->pointer_cancelled = 1;
        return;
    }

    if (device->dropped) {
        if (ev->type == EV_SYN && ev->code == SYN_REPORT) {
            device->dropped = 0;
            if (device->absolute) {
                struct input_absinfo ax,ay;
                if (ioctl(device->fd,EVIOCGABS(ABS_X),&ax)==0 &&
                    ioctl(device->fd,EVIOCGABS(ABS_Y),&ay)==0) {
                    device->abs_x=absolute_coord(ax.value,device->min_x,
                                                device->max_x,input->width);
                    device->abs_y=absolute_coord(ay.value,device->min_y,
                                                device->max_y,input->height);
                } else {
                    device->abs_x=input->pointer_x;
                    device->abs_y=input->pointer_y;
                }
                input->pointer_x=device->abs_x;
                input->pointer_y=device->abs_y;
            }
        }
        return;
    }

    if (device->absolute && ev->type == EV_ABS) {
        if (ev->code == ABS_X) {
            device->abs_x = absolute_coord(ev->value, device->min_x,
                                           device->max_x, input->width);
            device->abs_pending = 1;
        } else if (ev->code == ABS_Y) {
            device->abs_y = absolute_coord(ev->value, device->min_y,
                                           device->max_y, input->height);
            device->abs_pending = 1;
        }
    }

    if(ev->type==EV_REL && ev->code==REL_WHEEL){
        /* Saturate to keep arbitrary packets from overflowing the counter. */
        long value=(long)input->wheel_y+ev->value;
        input->wheel_y=value>100?100:value<-100?-100:(int)value;
    }
    if (ev->type == EV_REL && !device->absolute) {
        if (ev->code == REL_X)
            input->pointer_x = offset_coord(input->pointer_x, ev->value, input->width);
        else if (ev->code == REL_Y)
            input->pointer_y = offset_coord(input->pointer_y, ev->value, input->height);
    }

    if (ev->type == EV_KEY) {
        if (ev->code == BTN_LEFT || ev->code == BTN_TOUCH) {
            int down = device->release_pending ? 0 :
                       device->press_pending ? 1 : input->left_down;
            if (ev->value == 1 && !down) {
                device->press_pending = 1;
            } else if (ev->value == 0 && down) {
                device->release_pending = 1;
            }
        }

        if (ev->value == 1) {
            if (ev->code == KEY_ESC) input->escape_pressed = 1;
            if (ev->code == KEY_HOME) input->home_pressed = 1;
            if (ev->code == KEY_F3) input->tasks_pressed = 1;
            if (ev->code == KEY_ENTER || ev->code == KEY_KPENTER)
                input->enter_pressed = 1;
            if (ev->code == KEY_F2 || ev->code == KEY_POWER ||
                ev->code == KEY_SLEEP)
                input->lock_pressed = 1;
        }
    }

    if (ev->type == EV_SYN && ev->code == SYN_REPORT) {
        if (device->absolute && device->abs_pending) {
            input->pointer_x = device->abs_x;
            input->pointer_y = device->abs_y;
            device->abs_pending = 0;
        }
        /* Capture coordinates at each packet boundary. A complete
           drag may arrive in one batched poll. */
        if (device->press_pending) {
            input->left_down = 1;
            input->left_pressed = 1;
            input->left_released = 0;
            input->press_x = input->pointer_x;
            input->press_y = input->pointer_y;
            device->press_pending = 0;
        }
        if (device->release_pending) {
            input->left_down = 0;
            input->left_released = 1;
            input->release_x = input->pointer_x;
            input->release_y = input->pointer_y;
            device->release_pending = 0;
        }
    }
}

int smn_input_open(SMNInput *input, int width, int height)
{
    if (!input || width <= 0 || height <= 0)
        return -1;

    memset(input, 0, sizeof(*input));

    input->width = width;
    input->height = height;
    input->pointer_x = width / 2;
    input->pointer_y = height / 2;

    DIR *dir = opendir("/dev/input");
    if (!dir) {
        perror("SMN INPUT: opendir");
        return -1;
    }

    struct dirent *entry;

    while ((entry = readdir(dir)) != NULL) {
        if (!is_event_name(entry->d_name))
            continue;

        if (input->device_count >= SMN_INPUT_MAX_DEVICES)
            break;

        SMNInputDevice *device =
            &input->devices[input->device_count];

        int written = snprintf(
            device->path, sizeof(device->path),
            "/dev/input/%s", entry->d_name);

        if (written < 0 ||
            (size_t)written >= sizeof(device->path))
            continue;

        device->fd = open(
            device->path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);

        if (device->fd < 0) {
            perror(device->path);
            continue;
        }

        struct input_absinfo ax, ay;
        if (ioctl(device->fd, EVIOCGABS(ABS_X), &ax) == 0 &&
            ioctl(device->fd, EVIOCGABS(ABS_Y), &ay) == 0 &&
            ax.maximum > ax.minimum && ay.maximum > ay.minimum) {
            device->absolute = 1;
            device->min_x = ax.minimum;
            device->max_x = ax.maximum;
            device->min_y = ay.minimum;
            device->max_y = ay.maximum;
            device->abs_x = absolute_coord(ax.value, ax.minimum, ax.maximum, width);
            device->abs_y = absolute_coord(ay.value, ay.minimum, ay.maximum, height);
            input->absolute_count++;
        }
        printf("SMN INPUT: opened %s (%s)\n", device->path,
               device->absolute ? "absolute pointer" : "relative/keys");
        input->device_count++;
    }

    closedir(dir);

    if (input->device_count == 0) {
        fprintf(stderr, "SMN INPUT: no event devices found\n");
        return -1;
    }

    printf("SMN INPUT: %d devices ready\n", input->device_count);
    return 0;
}

int smn_input_poll_with_fds(SMNInput *input,int timeout_ms,const int *extra,size_t extra_count)
{
    if (!input || input->device_count <= 0 || input->device_count>SMN_INPUT_MAX_DEVICES ||
        timeout_ms < 0 || extra_count>16 || (extra_count && !extra))
        return -1;

    int previous_x = input->pointer_x;
    int previous_y = input->pointer_y;
    input->delta_x = 0;
    input->delta_y = 0;
    input->wheel_y = 0;
    input->left_pressed = 0;
    input->left_released = 0;
    input->pointer_cancelled = 0;
    input->lock_pressed = 0;
    input->tasks_pressed = 0;
    input->escape_pressed = 0;
    input->home_pressed = 0;
    input->enter_pressed = 0;

    struct pollfd fds[SMN_INPUT_MAX_DEVICES+16];

    for (int i = 0; i < input->device_count; ++i) {
        fds[i].fd = input->devices[i].fd;
        fds[i].events = POLLIN;
        fds[i].revents = 0;
    }

    for(size_t i=0;i<extra_count;i++)
        fds[(size_t)input->device_count+i]=(struct pollfd){.fd=extra[i],.events=POLLIN};
    int ready = poll(fds,(nfds_t)input->device_count+(nfds_t)extra_count,timeout_ms);

    if (ready < 0) {
        if (errno == EINTR)
            return 0;

        perror("SMN INPUT: poll");
        return -1;
    }

    if (ready == 0)
        return 0;

    for (int i = 0; i < input->device_count; ++i) {
        if (!(fds[i].revents & POLLIN))
            continue;

        for (;;) {
            struct input_event events[SMN_INPUT_EVENT_BATCH];

            ssize_t n = read(
                input->devices[i].fd,
                events,
                sizeof(events));

            if (n > 0) {
                if ((size_t)n % sizeof(events[0]) != 0) {
                    fprintf(stderr,
                            "SMN INPUT: incomplete event batch from %s\n",
                            input->devices[i].path);
                    break;
                }

                size_t count = (size_t)n / sizeof(events[0]);

                for (size_t j = 0; j < count; ++j)
                    process_event(input, &input->devices[i], &events[j]);

                continue;
            }

            if (n == 0)
                break;

            if (errno == EAGAIN || errno == EWOULDBLOCK)
                break;

            if (errno == EINTR)
                continue;

            perror(input->devices[i].path);
            break;
        }
    }

    input->delta_x = input->pointer_x - previous_x;
    input->delta_y = input->pointer_y - previous_y;

    return ready;
}

int smn_input_poll(SMNInput *input,int timeout_ms)
{
    return smn_input_poll_with_fds(input,timeout_ms,NULL,0);
}

void smn_input_close(SMNInput *input)
{
    if (!input)
        return;

    for (int i = 0; i < input->device_count; ++i) {
        if (input->devices[i].fd >= 0)
            close(input->devices[i].fd);

        input->devices[i].fd = -1;
    }

    input->device_count = 0;
    input->absolute_count = 0;
}
