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

/* line.c */
int line_cursor(void);
void line_reset(void);          /* the line was emptied */
void line_move(int cells);
void line_end(void);
void line_insert(char c);
void line_erase(int n);         /* characters before the cursor */
void line_set(const char* text);

/* complete.c */
void shell_complete(void);

/* shell.c */
void shell_error(const char* a, const char* b);
void shell_print_prompt(void);
void shell_clear_command(void);

/* dispatch.c, pipeline.c, exec.c */
const char* shell_builtin(int i);        /* the name of command i, or 0 after the last */
void shell_execute_command(const char* cmd);
void shell_run_pipeline(char* left, char* right);
int shell_run_program(const char* cmdline, size_t name_len, int background);

#endif
