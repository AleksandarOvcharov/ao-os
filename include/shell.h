#ifndef SHELL_H
#define SHELL_H

#include <stdint.h>

void shell_init(void);
void shell_run(void);
void shell_set_color(uint8_t color);
/* 1 if name is a command built into the shell. */
int shell_is_builtin(const char* name);

#endif
