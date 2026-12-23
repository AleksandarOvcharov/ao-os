#ifndef SHELL_H
#define SHELL_H

#include <stdint.h>

#define MAX_COMMAND_LENGTH 256
#define HISTORY_SIZE 10

/* What a shell remembers. Each terminal has one. */
typedef struct {
    char line[MAX_COMMAND_LENGTH];
    int length;
    int at;                         /* the cursor's place in line */
    char history[HISTORY_SIZE][MAX_COMMAND_LENGTH];     /* the newest first */
    int history_count, history_index, browsing;
    uint8_t color;
    volatile int waiting;           /* at the prompt */
    volatile int running;           /* a command, a program or the editor */
    volatile int closing;           /* it ends when it is back at the prompt */
} shell_t;

shell_t* shell_self(void);          /* the calling process's */
void shell_init(void);
void shell_reset(void);             /* as shell_init, without the greeting */
void shell_run(void);               /* returns when it is to close */
int shell_at_prompt(const shell_t* sh);     /* 1 if it waits for a command and nothing is typed yet */
void shell_set_color(uint8_t color);
/* 1 if name is a command built into the shell. */
int shell_is_builtin(const char* name);

#endif
