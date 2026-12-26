/* Host test: UTF-8 on its way through a terminal (kernel/drivers/display/terminal.c, select.c) and the command line in it
 * (kernel/shell/core/line.c). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vga.h"
#include "gfx.h"
#include "../../kernel/drivers/include/display_internal.h"
#include "../../kernel/shell/core/shell_internal.h"
#include "pmm.h"
#include "process.h"
#include "utf8.h"

static int checks, failed;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failed++; } } while (0)

#define COLS 10
static terminal_t* t;

/* The rest of the kernel */
uint64_t arch_irq_save(void) { return 0; }
void arch_irq_restore(uint64_t f) { (void)f; }
uint64_t pmm_alloc_pages(uint64_t n) { (void)n; return 0; }
void pmm_free_pages(uint64_t a, uint64_t n) { (void)a; (void)n; }
process_t* process_get_current(void) { static process_t p; p.term = t; return &p; }
shell_t* shell_self(void) { return &t->shell; }
int first_visible_line(const terminal_t* term) { (void)term; return 0; }
void render(terminal_t* term) { (void)term; }
void show_cursor(terminal_t* term) { (void)term; }
void show_nothing(terminal_t* term) { (void)term; }
void cursor_shape(void) {}
int fb_init(terminal_t* term) { (void)term; return 0; }
uint16_t* vga_memory;
uint8_t vga_entry_color(enum vga_color fg, enum vga_color bg) { return (uint8_t)(fg | bg << 4); }

/* A line of the terminal as UTF-8, without the spaces at its end. */
static const char* shown(int line) {
    static char out[4 * COLS + 1];
    int n = 0, end = COLS;
    const uint16_t* text = t->text + line * t->stride;
    while (end && text[end - 1] == ' ') end--;
    for (int i = 0; i < end; i++) n += utf8_put(text[i], out + n);
    out[n] = '\0';
    return out;
}
static int is(int line, const char* text) { return strcmp(shown(line), text) == 0; }

static void terminal(void) {
    const char* mixed = "a\xD0\xBF\xE2\x82\xAC\xF0\x9F\x98\x80" "b";    /* one of each length; the last is in no font */
    terminal_clear();
    terminal_writestring(mixed);
    CHECK(is(0, "a\xD0\xBF\xE2\x82\xAC\xEF\xBF\xBD" "b") && t->column == 5);
    terminal_clear();
    for (const char* s = mixed; *s; s++) terminal_putchar(*s);          /* a byte at a time */
    CHECK(is(0, "a\xD0\xBF\xE2\x82\xAC\xEF\xBF\xBD" "b") && t->column == 5);
    terminal_clear();
    terminal_writestring("\xD0" "a\xC0\xAF\xE2\x82");                      /* damaged; the last could still get its end */
    CHECK(is(0, "\xEF\xBF\xBD" "a\xEF\xBF\xBD\xEF\xBF\xBD"));
    terminal_writestring("\n");
    CHECK(is(0, "\xEF\xBF\xBD" "a\xEF\xBF\xBD\xEF\xBF\xBD\xEF\xBF\xBD") && t->line == 1 && t->column == 0);
    terminal_writestring("x\xD0");
    terminal_backspace();                                               /* what was unfinished does not come back */
    terminal_writestring("\xD0\xBF");
    CHECK(is(1, "\xD0\xBF"));

    terminal_clear();                                                   /* the last column is the tenth character, not the tenth byte */
    for (int i = 0; i < 12; i++) terminal_writestring("\xD0\xBF");
    CHECK(t->line == 1 && t->column == 2 && is(1, "\xD0\xBF\xD0\xBF"));
    char copy[200];
    terminal_select(t, 8, 0, 1);
    terminal_select(t, 1, 1, 0);
    CHECK(terminal_selected_max(t) <= sizeof copy && terminal_selected(t, copy, sizeof copy) == 6 && memcmp(copy, "\xD0\xBF\xD0\xBF\xD0\xBF", 6) == 0);
    terminal_select_none(t);

    terminal_put_line(3, "\xD0\xBF\xFFz", 4, 7);
    CHECK(is(3, "\xD0\xBF\xEF\xBF\xBDz"));
    CHECK(glyph_of(0x43F) == 0xEF && glyph_of('a') == 'a' && glyph_of(UTF8_BAD) == GLYPH_UNKNOWN && glyph_of(0x4E2D) == GLYPH_UNKNOWN && glyph_of(0x40D) == 0xC8);
}

static void line(void) {
    shell_t* sh = shell_self();
    terminal_clear();
    line_insert("a\xD0\xBF\xE2\x82\xAC" "b");
    CHECK(sh->length == 7 && t->column == 4 && is(0, "a\xD0\xBF\xE2\x82\xAC" "b"));
    line_left(); line_left(); line_left();
    CHECK(sh->at == 1 && t->column == 1);
    line_left(); line_left();
    CHECK(sh->at == 0 && t->column == 0);
    line_right(); line_right();
    CHECK(sh->at == 3 && t->column == 2);
    line_erase(utf8_before(sh->line, sh->at));                          /* Backspace */
    CHECK(strcmp(sh->line, "a\xE2\x82\xAC" "b") == 0 && t->column == 1 && is(0, "a\xE2\x82\xAC" "b"));
    line_insert("\xD0\x96");
    CHECK(sh->at == 3 && t->column == 2 && is(0, "a\xD0\x96\xE2\x82\xAC" "b"));
    line_end();
    line_right();
    CHECK(sh->at == sh->length && t->column == 4);
    line_set("\xD0\xBF");
    CHECK(sh->length == 2 && t->column == 1 && is(0, "\xD0\xBF"));
    line_set("");

    for (int i = 0; i < 200; i++) line_insert("\xD0\xBF");              /* full: no half of a character at the end */
    CHECK(sh->length == MAX_COMMAND_LENGTH - 2 && utf8_ok(sh->line, sh->length));
    line_insert("ab");
    CHECK(sh->length == MAX_COMMAND_LENGTH - 1 && sh->line[sh->length - 1] == 'a' && !sh->line[sh->length]);
    line_go(0);
    CHECK(t->line == 0 && t->column == 0);
    line_erase(5);
    CHECK(sh->length == MAX_COMMAND_LENGTH - 1);
    line_end();
    CHECK(t->line == 12 && t->column == 8);

    /* Any keys: the screen and the cursor are always those of the line. */
    static const char* const keys[] = { "a", "\xD0\xBF", "\xE2\x82\xAC", "\xD1\x8F" };
    int bad = 0;
    srand(1);
    terminal_clear();
    memset(sh, 0, sizeof *sh);
    for (int round = 0; round < 20000; round++) {
        int key = rand() % 9, at = sh->at;
        if (key < 4) { if (sh->length < 60) line_insert(keys[key]); }
        else if (key == 4) line_left();
        else if (key == 5) line_right();
        else if (key == 6) { if (at) line_erase(utf8_before(sh->line, at)); }
        else if (key == 7) { line_right(); line_erase(sh->at - at); }
        else line_go(rand() % 2 ? 0 : sh->length);
        int cursor = utf8_count(sh->line, sh->at), all = utf8_count(sh->line, sh->length);
        bad += !utf8_ok(sh->line, sh->length) || !utf8_ok(sh->line, sh->at) || (int)strlen(sh->line) != sh->length || t->line * COLS + t->column != cursor;
        const char* s = sh->line;
        for (int i = 0; i < all + 3; i++) {
            uint32_t u = ' ';
            if (i < all) s += utf8_next(s, UTF8_MAX, &u);
            bad += t->text[i] != u;
        }
    }
    CHECK(!bad);
}

int main(void) {
    t = calloc(1, sizeof *t);
    t->stride = t->cols = COLS;
    t->rows = 5;
    t->text = calloc(TERM_HISTORY * COLS, sizeof *t->text);
    t->colors = calloc(TERM_HISTORY, COLS);
    t->shown = calloc(5 * COLS, sizeof *t->shown);
    terminal();
    line();
    if (failed) return 1;
    printf("PASS terminal (%d checks)\n", checks);
    return 0;
}
