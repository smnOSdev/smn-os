#define _POSIX_C_SOURCE 200809L

#include "smn-input.h"

#include <dirent.h>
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

static void process_event(SMNInput *input,
                          const struct input_event *ev)
{
    if (ev->type == EV_REL) {
        if (ev->code == REL_X)
            input->delta_x += ev->value;
        else if (ev->code == REL_Y)
            input->delta_y += ev->value;
    }

    if (ev->type == EV_KEY) {
        if (ev->code == BTN_LEFT) {
            if (ev->value == 1 && !input->left_down)
                input->left_pressed = 1;

            if (ev->value == 1)
                input->left_down = 1;
            else if (ev->value == 0)
                input->left_down = 0;
        }

        if (ev->value == 1) {
            if (ev->code == KEY_ESC)
                input->escape_pressed = 1;

            if (ev->code == KEY_HOME)
                input->home_pressed = 1;

            if (ev->code == KEY_ENTER ||
                ev->code == KEY_KPENTER)
                input->enter_pressed = 1;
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

        printf("SMN INPUT: opened %s\n", device->path);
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

int smn_input_poll(SMNInput *input, int timeout_ms)
{
    if (!input || input->device_count <= 0 || timeout_ms < 0)
        return -1;

    input->delta_x = 0;
    input->delta_y = 0;
    input->left_pressed = 0;
    input->escape_pressed = 0;
    input->home_pressed = 0;
    input->enter_pressed = 0;

    struct pollfd fds[SMN_INPUT_MAX_DEVICES];

    for (int i = 0; i < input->device_count; ++i) {
        fds[i].fd = input->devices[i].fd;
        fds[i].events = POLLIN;
        fds[i].revents = 0;
    }

    int ready = poll(
        fds, (nfds_t)input->device_count, timeout_ms);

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
                    process_event(input, &events[j]);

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

    long px = (long)input->pointer_x + input->delta_x;
    long py = (long)input->pointer_y + input->delta_y;

    if (px < 0) px = 0;
    if (py < 0) py = 0;
    if (px >= input->width) px = input->width - 1;
    if (py >= input->height) py = input->height - 1;

    input->pointer_x = (int)px;
    input->pointer_y = (int)py;

    return ready;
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
}
