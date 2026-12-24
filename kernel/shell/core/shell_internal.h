#ifndef SHELL_INTERNAL_H
#define SHELL_INTERNAL_H

/* Private to kernel/shell/core/. */

#include "shell.h"
#include "string.h"
#include "vga.h"

#define MAX_COMMAND_LENGTH 256

extern char command_buffer[MAX_COMMAND_LENGTH];
extern int command_index;

/* history.c */
void history_reset(void);
void history_add(const char* cmd);
void history_up(void);
void history_down(void);
void history_stop_browsing(void);

/* shell.c */
void shell_error(const char* a, const char* b);
void shell_print_prompt(void);
void shell_clear_command(void);

/* complete.c */
void shell_complete(void);

/* dispatch.c, pipeline.c, exec.c */
void shell_execute_command(const char* cmd);
const char* shell_builtin(int i);                /* the name of command i, or 0 past the last */
void shell_run_pipeline(char* left, char* right);
int shell_run_program(const char* cmdline, size_t name_len, int background);

#endif
