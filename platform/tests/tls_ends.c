// A program that ends while its web requests and rooms open TLS on threads of their own, as a game does that's quit as it
// starts: nothing waits for them, and each opens one to the program's last moment (platform/src/rtc/tls.c). Linux, whose
// OpenSSL cleaned up beside them. Skipped (77) without OpenSSL.
#define _DEFAULT_SOURCE

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "rtc/rtc.h"

enum { ENDS = 20, THREADS = 8 };

static atomic_int opened;

static void *opens(void *arg)
{
    for (;;) {
        rtc_tls_free(rtc_tls_new("purrnet.dev"));
        opened++;
    }
    return arg;
}

int main(void)
{
    for (int i = 0; i < ENDS; i++) {
        const pid_t child = fork();
        if (child < 0) {
            perror("fork");
            return 1;
        }
        if (!child) {
            if (!rtc_tls_here()) exit(77);
            for (int t = 0; t < THREADS; t++) {
                pthread_t thread;
                if (pthread_create(&thread, NULL, opens, NULL)) exit(1);
                pthread_detach(thread);
            }
            while (opened < 2 * THREADS) usleep(500);
            usleep((useconds_t)i * 300);
            exit(0);
        }
        int status;
        if (waitpid(child, &status, 0) != child) {
            perror("waitpid");
            return 1;
        }
        if (WIFEXITED(status) && WEXITSTATUS(status) == 77) return 77;
        if (WIFSIGNALED(status) || WEXITSTATUS(status)) {
            fprintf(stderr, "FAIL: program %d of %d ended with %s\n", i + 1, ENDS, WIFSIGNALED(status) ? strsignal(WTERMSIG(status)) : "an exit code");
            return 1;
        }
    }
    printf("ok: %d programs ended while %d threads opened TLS\n", ENDS, THREADS);
    return 0;
}
