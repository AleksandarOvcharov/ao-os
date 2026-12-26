/* Host test: the list of windows, their sizes and what waits for them (kernel/aode/wm/). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wm/wm.h"
#include "ksignal.h"
#include "pmm.h"
#include "process.h"

#define W 640
#define H 480

static int checks, failed;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failed++; } } while (0)

/* The rest of the kernel. A surface is its own block, so that a checker sees a write past its end. */
static int pages, no_memory, irqs_off, last_signal;
static process_t program;

uint64_t pmm_alloc_pages(uint64_t n) {
    if (no_memory) return 0;
    pages += (int)n;
    return (uint64_t)(uintptr_t)malloc(n * PAGE_SIZE);
}
void pmm_free_pages(uint64_t p, uint64_t n) { pages -= (int)n; free((void*)(uintptr_t)p); }
uint64_t arch_irq_save(void) { return (uint64_t)irqs_off++; }
void arch_irq_restore(uint64_t flags) { irqs_off = (int)flags; }
process_t* process_get(uint64_t pid) { program.pid = pid; return &program; }
int signal_send(uint64_t pid, int sig) { (void)pid; last_signal = sig; return 0; }
uint64_t process_table_lock(void) { return 0; }
void process_table_unlock(uint64_t flags) { (void)flags; }
aode_config_t aode_config;
void aode_damage(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; }

void termwin_ask_close(window_t* win) { (void)win; }

/* The programs of the windows from back to front, as "213". */
static const char* order(void) {
    static char out[MAX_WINDOWS + 1];
    window_t* stack[MAX_WINDOWS];
    int n = window_stack(stack);
    for (int i = 0; i < n; i++) out[i] = (char)('0' + stack[i]->pid);
    out[n] = '\0';
    return out;
}

static window_t* program_opens(int pid) { return window_open("window", 200, 100, (uint64_t)pid, 1); }

static void close_all(void) {
    window_t* stack[MAX_WINDOWS];
    int n = window_stack(stack);
    for (int i = 0; i < n; i++) window_remove(stack[i]);
    CHECK(pages == 0 && irqs_off == 0);
}

static void test_order(void) {
    window_reset(W, H);
    CHECK(!window_focused() && !window_next());
    window_t* a = program_opens(1);
    window_t* b = program_opens(2);
    window_t* c = program_opens(3);
    CHECK(strcmp(order(), "123") == 0 && window_focused() == c && window_next() == a);
    window_show_desktop();
    CHECK(!window_focused() && a->minimized && b->minimized && c->minimized);
    window_show_desktop();
    CHECK(strcmp(order(), "123") == 0 && window_focused() == c && !a->minimized && !b->minimized);
    wm_activate(a->id);
    CHECK(strcmp(order(), "231") == 0 && window_focused() == a);
    wm_activate(a->id);
    CHECK(strcmp(order(), "231") == 0);
    wm_minimize(a->id);
    CHECK(strcmp(order(), "123") == 0 && window_focused() == c);
    wm_minimize(b->id);
    wm_minimize(c->id);
    CHECK(strcmp(order(), "321") == 0 && !window_focused());
    CHECK(!window_at(b->x + 20, b->y + 40));
    wm_activate(b->id);
    CHECK(strcmp(order(), "312") == 0 && window_focused() == b && !b->minimized);
    CHECK(window_at(b->x + 20, b->y + 40) == b);
    wm_activate(99);
    wm_minimize(99);
    CHECK(strcmp(order(), "312") == 0);

    wm_info_t list[MAX_WINDOWS];                    /* the taskbar's order does not change */
    CHECK(wm_list(list, MAX_WINDOWS) == 3 && list[0].id == a->id && list[1].id == b->id && list[2].id == c->id);
    CHECK(list[0].minimized && list[1].focused && !list[2].focused);
    CHECK(wm_list(list, 2) == 2);

    window_remove(b);
    CHECK(strcmp(order(), "31") == 0 && !window_focused() && !window_of(2));
    wm_activate(c->id);
    window_remove(a);
    CHECK(strcmp(order(), "3") == 0 && window_focused() == c);
    close_all();
}

static void test_maximize(void) {
    window_reset(W, H);
    window_t* win = window_open("", 200, 100, 1, 1);
    window_t* fixed = window_open("", 200, 100, 2, 0);
    int x = win->x, y = win->y;
    CHECK(frame_hit(win, x + BORDER + 200 - 11, y + 12) == HIT_CLOSE && frame_hit(win, x + BORDER + 200 - 29, y + 12) == HIT_MAXIMIZE
        && frame_hit(win, x + BORDER + 200 - 47, y + 12) == HIT_MINIMIZE && frame_hit(win, x + BORDER + 200 - 65, y + 12) == HIT_TITLE);
    CHECK(frame_hit(fixed, fixed->x + BORDER + 200 - 29, fixed->y + 12) == HIT_MINIMIZE);
    window_maximize(win);
    CHECK(win->maximized && !win->x && !win->y && win->w + 2 * BORDER == W && win->h + 2 * BORDER + TITLE_H + TASKBAR_HEIGHT == H);
    window_maximize(win);
    CHECK(!win->maximized && win->x == x && win->y == y && win->w == 200 && win->h == 100);
    window_place(win, PLACE_RIGHT);
    CHECK(win->maximized && win->x == W - W / 2 && !win->y && win->w + 2 * BORDER == W / 2);
    window_place(win, PLACE_LEFT);
    CHECK(!win->x && win->w + 2 * BORDER == W / 2);
    window_maximize(win);
    CHECK(!win->maximized && win->x == x && win->y == y && win->w == 200 && win->h == 100);
    no_memory = 1;
    window_maximize(win);
    CHECK(!win->maximized && win->x == x && win->w == 200);
    no_memory = 0;
    window_maximize(fixed);
    CHECK(!fixed->maximized && fixed->w == 200);
    close_all();
}

static void test_limits(void) {
    window_reset(W, H);
    for (int i = 0; i < MAX_WINDOWS; i++) CHECK(program_opens(i));
    int full = pages;
    CHECK(!program_opens(MAX_WINDOWS) && pages == full);
    window_remove(window_of(3));
    CHECK(program_opens(MAX_WINDOWS));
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
    CHECK(win->x >= 0 && win->y >= 0);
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
}

/* Something of the title can be dragged, whatever was done to the window. */
static void reachable(const window_t* win) {
    int found = 0;
    for (int x = 0; x < W; x++) for (int y = 0; y < H - TASKBAR_HEIGHT; y++) found += frame_hit(win, x, y) == HIT_TITLE && y >= win->y + BORDER && y < win->y + BORDER + TITLE_H;
    CHECK(found >= 40 * 16);
}

static void test_moves(void) {
    window_reset(W, H);
    window_t* win = window_open("", 300, 100, 1, 1);
    window_move(win, 50, 60);
    CHECK(win->x == 50 && win->y == 60);
    static const int far[] = { -5000, 0, 5000 };
    for (int i = 0; i < 9; i++) {
        window_move(win, far[i % 3], far[i / 3]);
        reachable(win);
    }
    window_move(win, -5000, 0);
    CHECK(win->x < -200);                           /* most of it may leave the screen */
    CHECK(window_resize(win, 96, 32) == 0);
    reachable(win);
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
    event(win, 1, 1); event(win, 2, 2); event(win, 1, 3); event(win, 1, 4); event(win, 3, 5);
    CHECK(window_pop_event(win, &e) && e.x == 1 && window_pop_event(win, &e) && e.x == 2);
    CHECK(window_pop_event(win, &e) && e.x == 4 && window_pop_event(win, &e) && e.x == 5 && !window_pop_event(win, &e));

    int n = 0, right = 1;
    for (int i = 0; i < 100; i++) event(win, 2, i);         /* full: the first ones stay */
    while (window_pop_event(win, &e)) right &= e.x == n++;
    CHECK(right && n == WQUEUE - 1);
    n = 0;
    for (int i = 1; i <= 100; i++) window_push_key(win, 0x410 + i);
    for (int key; (key = window_pop_key(win)); ) right &= key == 0x410 + ++n;
    CHECK(right && n == WQUEUE - 1);
    close_all();
}

static void test_closing(void) {
    mouse_event_t e;
    window_reset(W, H);
    window_t* win = program_opens(1);
    window_ask_close(win);
    CHECK(last_signal == SIGTERM);
    window_ask_close(win);
    CHECK(last_signal == SIGKILL);
    window_push_key(win, 'n');
    window_pop_key(win);
    window_ask_close(win);
    CHECK(last_signal == SIGTERM);
    event(win, 1, 1);                               /* a move is no sign of life, a button is */
    window_pop_event(win, &e);
    window_ask_close(win);
    CHECK(last_signal == SIGKILL);
    event(win, 2, 1);
    window_pop_event(win, &e);
    window_ask_close(win);
    CHECK(last_signal == SIGTERM);

    last_signal = 0;
    window_t* terminal = program_opens(0);
    window_ask_close(terminal);
    CHECK(last_signal == 0 && terminal->minimized);
    close_all();
}

int main(void) {
    test_order();
    test_limits();
    test_maximize();
    test_sizes();
    test_moves();
    test_queues();
    test_closing();
    if (failed) return 1;
    printf("PASS aode windows (%d checks)\n", checks);
    return 0;
}
