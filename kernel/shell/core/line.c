/* Editing the command line: the cursor can be anywhere in it, between two characters */
#include "shell_internal.h"
#include "utf8.h"

/* The cursor goes there; at: a place in the line, in bytes. */
void line_go(int at) {
    shell_t* sh = shell_self();
    if (at < 0 || at > sh->length) return;
    int from = sh->at;
    sh->at = at;
    if (at < from) terminal_move_cursor(-utf8_count(sh->line + at, from - at));
    else terminal_move_cursor(utf8_count(sh->line + from, at - from));
}

void line_left(void) {
    shell_t* sh = shell_self();
    if (sh->at) line_go(sh->at - utf8_before(sh->line, sh->at));
}

void line_right(void) {
    shell_t* sh = shell_self();
    uint32_t u;
    if (sh->at < sh->length) line_go(sh->at + utf8_next(sh->line + sh->at, sh->length - sh->at, &u));
}

void line_end(void) { line_go(shell_self()->length); }

/* What is behind the cursor, and the cursor back to where it was; gone: so many places are empty now. */
static void show_rest(const shell_t* sh, int gone) {
    int rest = sh->length - sh->at;
    terminal_write(sh->line + sh->at, (size_t)rest);
    for (int i = 0; i < gone; i++) terminal_write(" ", 1);
    if (rest || gone) terminal_move_cursor(-utf8_count(sh->line + sh->at, rest) - gone);
}

/* As many characters of text as there is room for. */
void line_insert(const char* text) {
    shell_t* sh = shell_self();
    int n = utf8_cut(text, MAX_COMMAND_LENGTH - 1 - sh->length);
    for (int i = sh->length; i >= sh->at; i--) sh->line[i + n] = sh->line[i];
    memcpy(sh->line + sh->at, text, (size_t)n);
    sh->length += n;
    sh->at += n;
    terminal_write(sh->line + sh->at - n, (size_t)n);
    show_rest(sh, 0);
}

/* Takes out n bytes before the cursor, which are whole characters. */
void line_erase(int n) {
    shell_t* sh = shell_self();
    if (n > sh->at) n = sh->at;
    if (n <= 0) return;
    int gone = utf8_count(sh->line + sh->at - n, n);
    line_go(sh->at - n);
    for (int i = sh->at; i + n <= sh->length; i++) sh->line[i] = sh->line[i + n];
    sh->length -= n;
    show_rest(sh, gone);
}

void line_set(const char* text) {
    shell_t* sh = shell_self();
    line_end();
    line_erase(sh->length);
    line_insert(text);
}
