#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static int run_process(char *const argv[])
{
    pid_t pid = fork();

    if (pid < 0) {
        perror("SMN CORE: fork");
        return -1;
    }

    if (pid == 0) {
        execv(argv[0], argv);
        perror(argv[0]);
        _exit(127);
    }

    printf("SMN CORE: started %s, PID=%ld\n",
           argv[0], (long)pid);

    for (;;) {
        int status = 0;
        pid_t child = waitpid(-1, &status, 0);

        if (child < 0) {
            if (errno == EINTR)
                continue;

            perror("SMN CORE: waitpid");
            return -1;
        }

        if (WIFEXITED(status)) {
            printf("SMN CORE: PID=%ld exited, code=%d\n",
                   (long)child, WEXITSTATUS(status));
        } else if (WIFSIGNALED(status)) {
            printf("SMN CORE: PID=%ld terminated, signal=%d\n",
                   (long)child, WTERMSIG(status));
        }

        if (child == pid)
            return status;
    }
}

int main(void)
{
    if (getpid() != 1) {
        fprintf(stderr, "SMN CORE: must run as PID 1\n");
        return EXIT_FAILURE;
    }

    setvbuf(stdout, NULL, _IONBF, 0);

    struct sigaction action = {0};
    action.sa_handler = SIG_DFL;
    sigemptyset(&action.sa_mask);
    sigaction(SIGCHLD, &action, NULL);

    puts("=================================");
    puts("SMN CORE v0.1");
    puts("SMN CORE: PID 1 running");
    puts("=================================");

    struct stat fb;

    if (stat("/dev/fb0", &fb) == 0 &&
        S_ISCHR(fb.st_mode) &&
        access("/bin/smn-home", X_OK) == 0) {

        char *home[] = {
            "/bin/smn-home",
            NULL
        };

        for (int attempt = 0; attempt < 3; ++attempt) {
            int status = run_process(home);

            if (status >= 0 &&
                WIFEXITED(status) &&
                WEXITSTATUS(status) == 0) {
                puts("SMN CORE: Home closed normally");
                break;
            }

            puts("SMN CORE: Home failed");
            sleep(1);
        }
    }

    puts("SMN CORE: entering development console");

    char *console[] = {
        "/usr/bin/setsid",
        "/bin/cttyhack",
        "/bin/sh",
        "-l",
        NULL
    };

    for (;;) {
        run_process(console);
        puts("SMN CORE: restarting development console");
        sleep(1);
    }
}
