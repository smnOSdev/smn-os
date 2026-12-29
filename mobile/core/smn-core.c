#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "smn-services.h"

static sigset_t watched;
static int power_request;
static const int signals[] = {SIGCHLD, SIGTERM, SIGUSR2};

static void wakeup(int signo)
{
    (void)signo;
}

static int setup_signals(void)
{
    sigemptyset(&watched);

    for (size_t i = 0; i < sizeof(signals) / sizeof(signals[0]); ++i)
        sigaddset(&watched, signals[i]);

    if (sigprocmask(SIG_BLOCK, &watched, NULL) < 0)
        return -1;

    struct sigaction sa = {0};
    sa.sa_handler = wakeup;
    sigemptyset(&sa.sa_mask);

    for (size_t i = 0; i < sizeof(signals) / sizeof(signals[0]); ++i) {
        if (sigaction(signals[i], &sa, NULL) < 0)
            return -1;
    }

    return 0;
}

/* Mark real milestones, not estimated boot durations. */
static void boot_mark(const char *stage)
{
    FILE *uptime = fopen("/proc/uptime", "r");
    if (!uptime)
        return;
    double elapsed;
    int ok = fscanf(uptime, "%lf", &elapsed);
    fclose(uptime);
    if (ok != 1)
        return;

    FILE *log = fopen("/run/smn/boot-times.log", "a");
    if (!log)
        return;
    fprintf(log, "%.2f %s\n", elapsed, stage);
    fclose(log);
}

static int remaining_until(const struct timespec *deadline,
                           struct timespec *remaining)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) < 0)
        return -1;

    remaining->tv_sec = deadline->tv_sec - now.tv_sec;
    remaining->tv_nsec = deadline->tv_nsec - now.tv_nsec;
    if (remaining->tv_nsec < 0) {
        remaining->tv_sec--;
        remaining->tv_nsec += 1000000000L;
    }

    return remaining->tv_sec > 0 ||
           (remaining->tv_sec == 0 && remaining->tv_nsec > 0);
}

/* Retry backoff is interruptible by power requests. */
static void retry_delay(void)
{
    struct timespec deadline, remaining;
    if (clock_gettime(CLOCK_MONOTONIC, &deadline) < 0)
        return;
    deadline.tv_sec += 1;

    while (remaining_until(&deadline, &remaining) > 0) {
        int sig = sigtimedwait(&watched, NULL, &remaining);
        if (sig == SIGTERM || sig == SIGUSR2) {
            power_request = sig;
            return;
        }
        if (sig < 0 && errno != EINTR)
            return;
    }
}

static pid_t spawn_process(char *const argv[])
{
    pid_t pid = fork();

    if (pid < 0) {
        perror("SMN CORE: fork");
        return -1;
    }

    if (pid == 0) {
        struct sigaction sa = {0};
        sa.sa_handler = SIG_DFL;
        sigemptyset(&sa.sa_mask);

        for (size_t i = 0; i < sizeof(signals) / sizeof(signals[0]); ++i)
            if (sigaction(signals[i], &sa, NULL) < 0)
                _exit(126);

        if (sigprocmask(SIG_UNBLOCK, &watched, NULL) < 0)
            _exit(126);

        execv(argv[0], argv);
        perror(argv[0]);
        _exit(127);
    }

    printf("SMN CORE: started %s, PID=%ld\n",
           argv[0], (long)pid);

    return pid;
}

static int run_process(char *const argv[])
{
    pid_t pid = spawn_process(argv);

    if (pid < 0)
        return -1;

    if (strcmp(argv[0], "/bin/smn-home") == 0)
        boot_mark("home_spawn");

    for (;;) {
        smn_services_start_due(spawn_process);

        int status;
        pid_t child = waitpid(-1, &status, WNOHANG);

        if (child > 0) {
            if (WIFEXITED(status))
                printf("SMN CORE: PID=%ld exited, code=%d\n",
                       (long)child, WEXITSTATUS(status));
            else if (WIFSIGNALED(status))
                printf("SMN CORE: PID=%ld terminated, signal=%d\n",
                       (long)child, WTERMSIG(status));

            smn_services_reaped(child);

            if (child == pid)
                return status;

            continue;
        }

        if (child < 0) {
            if (errno == EINTR)
                continue;

            perror("SMN CORE: waitpid");
            return -1;
        }

        struct timespec timeout;
        int sig;

        if (smn_services_timeout(&timeout))
            sig = sigtimedwait(&watched, NULL, &timeout);
        else
            sig = sigwaitinfo(&watched, NULL);

        if (sig == SIGTERM || sig == SIGUSR2) {
            power_request = sig;
            return -1;
        }

        if (sig < 0 && errno != EINTR && errno != EAGAIN) {
            perror("SMN CORE: sigwaitinfo");
            return -1;
        }
    }
}

/* Reap immediately on SIGCHLD; keep the existing three-second limit. */
static void wait_for_children(void)
{
    struct timespec deadline, remaining;
    if (clock_gettime(CLOCK_MONOTONIC, &deadline) < 0)
        return;
    deadline.tv_sec += 3;

    for (;;) {
        pid_t child;
        do {
            child = waitpid(-1, NULL, WNOHANG);
        } while (child > 0 || (child < 0 && errno == EINTR));

        if (child < 0)
            return;
        if (remaining_until(&deadline, &remaining) <= 0)
            return;

        /* The signals are blocked. There is no waitpid/sleep race. */
        int sig = sigtimedwait(&watched, NULL, &remaining);
        if (sig < 0 && errno != EINTR)
            return;
    }
}

static void shutdown_system(void)
{
    puts("SMN CORE: stopping userspace");

    if (kill(-1, SIGTERM) < 0 && errno != ESRCH)
        perror("SMN CORE: terminate");

    wait_for_children();

    if (kill(-1, SIGKILL) < 0 && errno != ESRCH)
        perror("SMN CORE: kill");

    wait_for_children();

    sync();

    if (umount("/mnt/data") == 0)
        puts("SMN CORE: data unmounted");
    else if (errno != EINVAL && errno != ENOENT)
        perror("SMN CORE: umount data");

    sync();

    if (power_request == SIGUSR2) {
        puts("SMN CORE: powering off");
        reboot(RB_POWER_OFF);
    } else {
        puts("SMN CORE: rebooting");
        reboot(RB_AUTOBOOT);
    }

    perror("SMN CORE: reboot syscall");

    for (;;)
        sleep(1);
}

int main(void)
{
    if (getpid() != 1) {
        fprintf(stderr, "SMN CORE: must run as PID 1\n");
        return EXIT_FAILURE;
    }

    setvbuf(stdout, NULL, _IONBF, 0);

    if (setup_signals() < 0) {
        perror("SMN CORE: setup signals");

        for (;;)
            sleep(1);
    }

    puts("SMN CORE v0.4");
    puts("SMN CORE: PID 1 running");

    boot_mark("core_ready");

    /* Use an ordinary child of PID 1 so DHCP cannot hold up Home.
       The existing child reaping and shutdown paths manage this job. */
    if (access("/sys/class/net/eth0", F_OK) == 0) {
        char *network[] = {
            "/usr/local/bin/smn-net", "boot", "eth0", NULL
        };
        if (spawn_process(network) > 0)
            boot_mark("network_spawn");
    }

    struct stat fb;

    if (stat("/dev/fb0", &fb) == 0 &&
        S_ISCHR(fb.st_mode) &&
        access("/bin/smn-home", X_OK) == 0) {

        char *home[] = {"/bin/smn-home", NULL};

        for (int attempt = 0; attempt < 3 && !power_request; ++attempt) {
            int status = run_process(home);

            if (power_request)
                break;

            if (status >= 0 && WIFEXITED(status) &&
                WEXITSTATUS(status) == 0) {
                puts("SMN CORE: Home closed normally");
                break;
            }

            puts("SMN CORE: Home failed");
            retry_delay();
        }
    }

    char *console[] = {
        "/usr/bin/setsid",
        "/bin/cttyhack",
        "/bin/sh",
        "-l",
        NULL
    };

    while (!power_request) {
        run_process(console);

        if (!power_request) {
            puts("SMN CORE: restarting development console");
            retry_delay();
        }
    }

    shutdown_system();
    return EXIT_FAILURE;
}
