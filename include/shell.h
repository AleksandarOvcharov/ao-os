#ifndef SHELL_H
#define SHELL_H

#include <stdint.h>

void shell_init(void);
void shell_run(void);
int shell_at_prompt(void);      /* 1 if it waits for a command and nothing is typed yet */
int shell_is_running(void);     /* 1 while it runs a command, a program or the editor */
void shell_set_color(uint8_t color);
/* 1 if name is a command built into the shell. */
int shell_is_builtin(const char* name);

#endif
