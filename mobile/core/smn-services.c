#define _POSIX_C_SOURCE 200809L

#include "smn-services.h"
#include <stdint.h>
#include <stdio.h>

typedef struct {
    const char *name;
    char *const *argv;
    pid_t pid;
    unsigned failures;
    int disabled;
    int64_t started_at;
    int64_t retry_at;
} SMNService;

static char *logd_argv[] = {
    "/sbin/syslogd", "-n", "-O",
    "/run/smn/system.log", NULL
};

static SMNService services[] = {
    { .name = "logd", .argv = logd_argv }
};

static int64_t now_ms(void)
{
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) < 0)
        return 0;

    return (int64_t)ts.tv_sec * 1000 +
           ts.tv_nsec / 1000000L;
}

static void retry(SMNService *s, int64_t now)
{
    if (s->started_at > 0 &&
        now - s->started_at >= 30000)
        s->failures = 0;

    s->pid = 0;
    s->started_at = 0;
    ++s->failures;

    if (s->failures > 3) {
        s->disabled = 1;

        printf("SMN SERVICE: %s disabled after repeated failures\n",
               s->name);
        return;
    }

    int64_t delay = 1000LL << (s->failures - 1);
    s->retry_at = now + delay;

    printf("SMN SERVICE: %s restart %u scheduled\n",
           s->name, s->failures);
}

void smn_services_start_due(pid_t (*spawn)(char *const []))
{
    int64_t now = now_ms();

    for (size_t i = 0; i < sizeof(services) / sizeof(services[0]); ++i) {
        SMNService *s = &services[i];

        if (s->disabled || s->pid > 0 || now < s->retry_at)
            continue;

        s->pid = spawn(s->argv);

        if (s->pid > 0) {
            s->started_at = now;

            printf("SMN SERVICE: %s started, PID=%ld\n",
                   s->name, (long)s->pid);
        } else {
            retry(s, now);
        }
    }
}

void smn_services_reaped(pid_t pid)
{
    for (size_t i = 0; i < sizeof(services) / sizeof(services[0]); ++i) {
        SMNService *s = &services[i];

        if (pid > 0 && s->pid == pid) {
            retry(s, now_ms());
            return;
        }
    }
}

int smn_services_timeout(struct timespec *timeout)
{
    int64_t now = now_ms();
    int64_t delay = -1;

    for (size_t i = 0; i < sizeof(services) / sizeof(services[0]); ++i) {
        SMNService *s = &services[i];

        if (s->disabled || s->pid > 0)
            continue;

        int64_t remaining = s->retry_at - now;

        if (remaining < 0)
            remaining = 0;

        if (delay < 0 || remaining < delay)
            delay = remaining;
    }

    if (delay < 0)
        return 0;

    timeout->tv_sec = (time_t)(delay / 1000);
    timeout->tv_nsec = (long)((delay % 1000) * 1000000);

    return 1;
}
