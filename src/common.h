#ifndef COMMON_H
#define COMMON_H

#include <stdbool.h>
#include <stdint.h>
#include <signal.h>

extern volatile sig_atomic_t stopping;

int install_signals(void);
int64_t now_ms(void);
bool parse_int(const char *text, int *result);

#endif
