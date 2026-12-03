#include "common.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

volatile sig_atomic_t stopping = 0;

static void stop_handler(int sig) {
    (void)sig;
    stopping = 1;
}

int install_signals(void) {
    struct sigaction action = {0};
    action.sa_handler = stop_handler;
    sigemptyset(&action.sa_mask);

    if (sigaction(SIGINT, &action, NULL) < 0 || sigaction(SIGTERM, &action, NULL) < 0) {
        return -1;
    }

    return signal(SIGPIPE, SIG_IGN) == SIG_ERR ? -1 : 0;
}

int64_t now_ms(void) {
    struct timespec time;
    if (clock_gettime(CLOCK_MONOTONIC, &time) < 0) {
        perror("clock_gettime");
        exit(EXIT_FAILURE);
    }

    return time.tv_sec * 1000 + time.tv_nsec / 1000000;
}

bool parse_int(const char *text, int *result) {
    char *end;
    errno = 0;
    const long value = strtol(text, &end, 10);

    if (errno || end == text || *end || value < INT_MIN || value > INT_MAX) {
        return false;
    }

    *result = (int)value;
    return true;
}
