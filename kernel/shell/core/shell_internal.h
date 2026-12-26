#ifndef SHELL_INTERNAL_H
#define SHELL_INTERNAL_H

/* Private to kernel/shell/core/. */

#include "shell.h"
#include "string.h"
#include "vga.h"

/* history.c */
void history_reset(void);
void history_add(const char* cmd);
void history_up(void);
void history_down(void);
void history_stop_browsing(void);

/* line.c */
void line_go(int at);           /* a place in the line, in bytes */
void line_left(void);
void line_right(void);
void line_end(void);
void line_insert(const char* text);
void line_erase(int n);         /* bytes before the cursor */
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
int shell_is_program(const char* s, size_t name_len);   /* 1 if it ends in .aob or is found without it */
int shell_run_program(const char* cmdline, size_t name_len, int background);

#endif
