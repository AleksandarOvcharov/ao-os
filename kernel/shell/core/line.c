/* Editing the command line: the cursor can be anywhere in it */
#include "shell_internal.h"

void line_move(int cells) {
    shell_t* sh = shell_self();
    if (sh->at + cells < 0 || sh->at + cells > sh->length) return;
    sh->at += cells;
    terminal_move_cursor(cells);
}

void line_end(void) { line_move(shell_self()->length - shell_self()->at); }

void line_insert(char c) {
    shell_t* sh = shell_self();
    if (sh->length >= MAX_COMMAND_LENGTH - 1) return;
    for (int i = sh->length; i > sh->at; i--) sh->line[i] = sh->line[i - 1];
    sh->line[sh->at] = c;
    sh->line[++sh->length] = '\0';
    terminal_write(sh->line + sh->at, (size_t)(sh->length - sh->at));
    sh->at++;
    if (sh->at < sh->length) terminal_move_cursor(sh->at - sh->length);
}

/* Takes out n characters before the cursor. */
void line_erase(int n) {
    shell_t* sh = shell_self();
    if (n > sh->at) n = sh->at;
    if (n <= 0) return;
    line_move(-n);
    for (int i = sh->at; i + n <= sh->length; i++) sh->line[i] = sh->line[i + n];
    sh->length -= n;
    terminal_write(sh->line + sh->at, (size_t)(sh->length - sh->at));
    for (int i = 0; i < n; i++) terminal_write(" ", 1);
    terminal_move_cursor(sh->at - sh->length - n);
}

void line_set(const char* text) {
    shell_t* sh = shell_self();
    line_end();
    line_erase(sh->length);
    while (*text) line_insert(*text++);
}
