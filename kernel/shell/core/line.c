/* Editing the command line: the cursor can be anywhere in it */
#include "shell_internal.h"

static int at;                                  /* the cursor's place in command_buffer */

int line_cursor(void) { return at; }
void line_reset(void) { at = 0; }

void line_move(int cells) {
    if (at + cells < 0 || at + cells > command_index) return;
    at += cells;
    terminal_move_cursor(cells);
}

void line_end(void) { line_move(command_index - at); }

void line_insert(char c) {
    if (command_index >= MAX_COMMAND_LENGTH - 1) return;
    for (int i = command_index; i > at; i--) command_buffer[i] = command_buffer[i - 1];
    command_buffer[at] = c;
    command_buffer[++command_index] = '\0';
    terminal_write(command_buffer + at, (size_t)(command_index - at));
    at++;
    if (at < command_index) terminal_move_cursor(at - command_index);
}

/* Takes out n characters before the cursor. */
void line_erase(int n) {
    if (n > at) n = at;
    if (n <= 0) return;
    line_move(-n);
    for (int i = at; i + n <= command_index; i++) command_buffer[i] = command_buffer[i + n];
    command_index -= n;
    terminal_write(command_buffer + at, (size_t)(command_index - at));
    for (int i = 0; i < n; i++) terminal_write(" ", 1);
    terminal_move_cursor(at - command_index - n);
}

void line_set(const char* text) {
    line_end();
    line_erase(command_index);
    while (*text) line_insert(*text++);
}
