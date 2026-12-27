/* Host test: windows as the kernel has them (kernel/window/): their surfaces, sizes what waits for them, and /etc/aode.cfg. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "window.h"
#include "fs.h"
#include "pmm.h"
#include "process.h"

#define W 640
#define H 480

static int checks, failed;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failed++; } } while (0)

/* The rest of the kernel. A surface is its own block, so that a checker sees a write past its end. */
static int pages, no_memory, irqs_off;
static process_t program;

uint64_t pmm_alloc_pages(uint64_t n) {
    if (no_memory) return 0;
    pages += (int)n;
    return (uint64_t)(uintptr_t)malloc(n * PAGE_SIZE);
}
void pmm_free_pages(uint64_t p, uint64_t n) { pages -= (int)n; free((void*)(uintptr_t)p); }
uint64_t arch_irq_save(void) { return (uint64_t)irqs_off++; }
void arch_irq_restore(uint64_t flags) { irqs_off = (int)flags; }
process_t* process_get(uint64_t pid) { program.pid = pid; strcpy(program.name, "paint"); return &program; }
uint64_t process_table_lock(void) { return 0; }
void process_table_unlock(uint64_t flags) { (void)flags; }

static char cfg[1024];
static int cfg_len = -1;
void fs_lock(void) {}
void fs_unlock(void) {}
int fs_read_at(const char* name, uint32_t at, char* out, uint32_t len) {
    if (strcmp(name, "/etc/aode.cfg") != 0 || cfg_len < 0) return -1;
    if (len > (uint32_t)cfg_len - at) len = (uint32_t)cfg_len - at;
    memcpy(out, cfg + at, len);
    return (int)len;
}
int fs_create(const char* name, const char* data, uint32_t size) {
    if (strcmp(name, "/etc/aode.cfg") != 0) return -1;
    memcpy(cfg, data, size);
    cfg_len = (int)size;
    return 0;
}

static window_t* program_opens(int pid) { return window_open("window", 200, 100, (uint64_t)pid, 1); }

static void close_all(void) {
    while (window_next(0)) window_remove(window_next(0));
    CHECK(pages == 0 && irqs_off == 0);
}

static void test_list(void) {
    window_reset(W, H);
    CHECK(!window_next(0) && !window_front() && !window_of(1));
    window_t *a = program_opens(1), *b = program_opens(2), *c = program_opens(3);
    CHECK(window_next(0) == a && window_next(a->id) == b && window_next(b->id) == c && !window_next(c->id));
    CHECK(window_of(2) == b && window_by_id(c->id) == c && !window_by_id(99) && strcmp(a->icon, "paint") == 0);
    window_to_front(b->id);
    CHECK(window_front() == b);
    window_remove(b);
    CHECK(!window_front() && !window_of(2) && window_next(a->id) == c);
    b = program_opens(4);                           /* in the free place, but the newest */
    CHECK(window_next(c->id) == b && !window_front());
    close_all();
}

static void test_limits(void) {
    window_reset(W, H);
    for (int i = 0; i < DESK_WINDOWS_MAX; i++) CHECK(program_opens(i));
    int full = pages;
    CHECK(!program_opens(DESK_WINDOWS_MAX) && pages == full);
    window_remove(window_of(3));
    CHECK(program_opens(DESK_WINDOWS_MAX));
    close_all();

    window_t* only = program_opens(5);
    full = pages;
    CHECK(!program_opens(5) && pages == full);      /* one for each program */
    only->dead = 1;
    CHECK(program_opens(5));                        /* the number belongs to a new program now */
    close_all();

    no_memory = 1;
    CHECK(!program_opens(1));
    no_memory = 0;
    window_shut();
    CHECK(!program_opens(1) && pages == 0);
}

static void size_is(int w, int h, int want_w, int want_h) {
    window_t* win = window_open("a title that is much longer than sixty-three characters, which is what is kept of it", w, h, 1, 1);
    CHECK(win && win->w == want_w && win->h == want_h && strlen(win->title) == WINDOW_TITLE - 1);
    if (!win) return;
    memset(win->pixels, 7, (size_t)want_w * (size_t)want_h * 4);
    window_remove(win);
}

static void test_sizes(void) {
    window_reset(W, H);
    CHECK(!window_open("", 0, 50, 1, 1) && !window_open("", 50, 0, 1, 1) && !window_open("", -5, 50, 1, 1));
    size_is(1, 1, 96, 32);
    size_is(96, 32, 96, 32);
    size_is(W, H, W, H);
    size_is(W + 1, H + 1, W, H);
    size_is(0x7FFFFFFF, 0x7FFFFFFF, W, H);

    window_t* win = window_open("", 100, 50, 1, 1);
    for (int i = 0; i < 100 * 50; i++) win->pixels[i] = (uint32_t)i;
    CHECK(window_resize(win, 200, 80) == 0 && win->pixels[49 * 200 + 99] == 49 * 100 + 99 && win->pixels[100] == C_FACE);
    CHECK(window_resize(win, 97, 40) == 0 && win->pixels[39 * 97 + 96] == 39 * 100 + 96);
    CHECK(window_resize(win, 0, 0) == 0 && win->w == 96 && win->h == 32);
    CHECK(window_resize(win, 5000, 5000) == 0 && win->w == W && win->h == H);
    no_memory = 1;
    CHECK(window_resize(win, 100, 100) == -1 && win->w == W && win->h == H);
    no_memory = 0;
    close_all();

    terminal_t t = { .cols = 80, .rows = 25 };
    win = window_open_terminal("Terminal", &t, 0);
    CHECK(win && win->w == 80 && win->h == 25 && !win->pixels && strcmp(win->icon, "terminal") == 0);
    CHECK(window_resize(win, 200, 200) == -1 && win->w == 80);
    close_all();
}

static int changed_is(const window_t* win, int x0, int y0, int x1, int y1) { return win->x0 == x0 && win->y0 == y0 && win->x1 == x1 && win->y1 == y1; }

static void test_changes(void) {
    window_reset(W, H);
    window_t* win = program_opens(1);
    CHECK(win->x0 >= win->x1);
    window_changed(win, -5, 90, 10, 50);            /* cut to the window */
    CHECK(changed_is(win, 0, 90, 5, 100));
    window_changed(win, 20, 10, 5, 5);              /* both of them */
    CHECK(changed_is(win, 0, 10, 25, 100));
    window_changed(win, 200, 0, 5, 5);              /* nothing of it is in the window */
    window_changed(win, 0, -9, 5, 9);
    window_changed(win, 0, 0, -5, 5);
    CHECK(changed_is(win, 0, 10, 25, 100));
    close_all();
}

static void event(window_t* win, int type, int x) {
    mouse_event_t e = { .type = type, .x = x };
    window_push_event(win, &e);
}

static void test_queues(void) {
    mouse_event_t e;
    window_reset(W, H);
    window_t* win = program_opens(1);
    CHECK(!window_pop_event(win, &e) && !window_pop_key(win));

    for (int i = 0; i < 100; i++) event(win, 1, i);         /* moves become one, the last */
    CHECK(window_pop_event(win, &e) && e.x == 99 && !window_pop_event(win, &e));
    CHECK(win->took == 0);                                  /* a move is no sign of life, a button is */
    event(win, 1, 1); event(win, 2, 2); event(win, 1, 3); event(win, 1, 4); event(win, 3, 5);
    CHECK(window_pop_event(win, &e) && e.x == 1 && window_pop_event(win, &e) && e.x == 2);
    CHECK(window_pop_event(win, &e) && e.x == 4 && window_pop_event(win, &e) && e.x == 5 && !window_pop_event(win, &e));
    CHECK(win->took == 1);

    int n = 0, right = 1;
    for (int i = 0; i < 100; i++) event(win, 2, i);         /* full: the first ones stay */
    while (window_pop_event(win, &e)) right &= e.x == n++;
    CHECK(right && n == WQUEUE - 1);
    n = 0;
    uint32_t took = win->took;
    for (int i = 1; i <= 100; i++) window_push_key(win, 0x410 + i);
    for (int key; (key = window_pop_key(win)); ) right &= key == 0x410 + ++n;
    CHECK(right && n == WQUEUE - 1 && win->took == took + (uint32_t)n);
    close_all();
}

static void config_is(const char* text, int boot, uint32_t color) {
    strcpy(cfg, text);
    cfg_len = (int)strlen(text);
    aode_config_load();
    if (aode_config.boot != boot || aode_config.color != color) printf("with <%s>:\n", text);
    CHECK(aode_config.boot == boot && aode_config.color == color);
}

static void test_config(void) {
    aode_config_load();
    CHECK(aode_config.boot == 0 && aode_config.color == C_DESKTOP);     /* no file */
    config_is("boot=1\ncolor=12aBfF\n", 1, 0x12ABFF);
    config_is("", 1, 0x12ABFF);                                         /* being written: keep */
    config_is("color=102030\r\nboot=1", 1, 0x102030);
    config_is("boot=2\nboot\n=\n\ncolor=12345\ncolor=1234567\ncolor=12345G\ncolor=\nnonsense", 0, C_DESKTOP);
    config_is("junk\nboot=1\ncolor=\n", 1, C_DESKTOP);
    memset(cfg, 'x', sizeof cfg);
    cfg_len = sizeof cfg;
    aode_config_load();
    CHECK(aode_config.boot == 0 && aode_config.color == C_DESKTOP);     /* longer than the buffer */
    aode_config.boot = 1;
    aode_config.color = 0x00A0F9;
    CHECK(aode_config_save() == 0 && cfg_len == 27 && memcmp(cfg, "boot=1\ncolor=00A0F9\ndark=0\n", 27) == 0);
    config_is("dark=1\nboot=0\n", 0, C_DESKTOP);
    CHECK(aode_config.dark == 1 && aode_config_save() == 0 && memcmp(cfg + 20, "dark=1\n", 7) == 0);
    config_is("dark=2\n", 0, C_DESKTOP);
    CHECK(aode_config.dark == 0);
}

int main(void) {
    test_config();
    test_list();
    test_limits();
    test_sizes();
    test_changes();
    test_queues();
    if (failed) return 1;
    printf("PASS windows in the kernel (%d checks)\n", checks);
    return 0;
}
