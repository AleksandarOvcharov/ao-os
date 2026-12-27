/* Host test: the desktop's list of windows (apps/desktop/aode/wm/): order, places, and what it learns from the kernel. */
#include <stdio.h>
#include <string.h>
#include "wm/wm.h"

#define W 640
#define H 480

static int checks, failed;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failed++; } } while (0)

/* The kernel: its windows, and what it was asked last */
static desk_window_t have[MAX_WINDOWS];
static int count, next_id = 1, no_memory, forced, closed, answer, told, front, front_x;
static char said[64];
desk_state_t state;

int sys_windows(desk_window_t* out, int max) {
    (void)max;
    memcpy(out, have, (size_t)count * sizeof have[0]);
    for (int i = 0; i < count; i++) have[i].x0 = have[i].x1 = 0;
    return count;
}
int sys_resize(int id, int w, int h) { (void)id; (void)w; (void)h; return no_memory ? -1 : 0; }
int sys_close(int id, int force) { closed = id; forced = force; return answer; }
void sys_place(int id, int x, int y, int is_front) { (void)y; told++; if (is_front) { front = id; front_x = x; } }
void inside_draw(canvas_t* c, const window_t* win) { (void)c; (void)win; }
int terminal_w(int cols) { return cols * 9 + 16; }
int terminal_h(int rows) { return rows * 18 + 16; }
void taskbar_say(const char* text) { strcpy(said, text); }

static int dx, dy, dw, dh;
void aode_damage(int x, int y, int w, int h) { dx = x; dy = y; dw = w; dh = h; }
void terminal_damage(const window_t* win, int x0, int y0, int x1, int y1) { (void)win; dx = x0; dy = y0; dw = x1; dh = y1; }

/* The programs of the windows from back to front, as "213". */
static const char* order(void) {
    static char out[MAX_WINDOWS + 1];
    window_t* stack[MAX_WINDOWS];
    int n = window_stack(stack);
    for (int i = 0; i < n; i++) out[i] = (char)('0' + stack[i]->program);
    out[n] = '\0';
    return out;
}

static window_t* opens(int w, int h, int program, int resizable) {
    have[count++] = (desk_window_t){ .id = next_id++, .program = program, .w = w, .h = h, .resizable = resizable, .title = "window" };
    window_sync();
    return window_by_id(next_id - 1);
}

static window_t* program_opens(int pid) { return opens(200, 100, pid, 1); }

static void window_remove(const window_t* win) {
    int i = 0;
    while (have[i].id != win->id) i++;
    for (count--; i < count; i++) have[i] = have[i + 1];
    window_sync();
}

static void close_all(void) {
    count = 0;
    window_sync();
    CHECK(!order()[0]);
    next_id = 1;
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
    window_t* win = opens(200, 100, 1, 1);
    window_t* fixed = opens(200, 100, 2, 0);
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

/* Something of the title can be dragged, whatever was done to the window. */
static void reachable(const window_t* win) {
    int found = 0;
    for (int x = 0; x < W; x++) for (int y = 0; y < H - TASKBAR_HEIGHT; y++) found += frame_hit(win, x, y) == HIT_TITLE && y >= win->y + BORDER && y < win->y + BORDER + TITLE_H;
    CHECK(found >= 40 * 16);
}

static void test_moves(void) {
    window_reset(W, H);
    window_t* win = opens(300, 100, 1, 1);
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

/* Each is on the screen; one that the kernel does not have any more is gone; a desktop that starts again finds all. */
static void test_sync(void) {
    window_reset(W, H);
    for (int i = 0; i < MAX_WINDOWS; i++) {
        window_t* win = program_opens(i);
        CHECK(win && win->x >= 0 && win->y >= 0 && window_focused() == win);
    }
    wm_minimize(5);
    window_reset(W, H);
    window_sync();
    CHECK(strlen(order()) == MAX_WINDOWS && order()[0] == '0' && window_focused()->id == MAX_WINDOWS);
    close_all();

    window_t* win = program_opens(1);
    have[0].x0 = 10; have[0].y0 = 20; have[0].x1 = 15; have[0].y1 = 30;
    window_sync();
    CHECK(dx == win->x + BORDER + 10 && dy == win->y + BORDER + TITLE_H + 20 && dw == 5 && dh == 10);
    strcpy(have[0].title, "another");
    window_sync();
    CHECK(strcmp(win->title, "another") == 0 && dw == 200 + 2 * BORDER);
    dw = 0;
    window_sync();
    CHECK(dw == 0);                                 /* nothing new */

    have[count++] = (desk_window_t){ .id = next_id++, .terminal = DESK_IS_TERMINAL, .w = 80, .h = 25, .title = "Terminal" };
    window_sync();
    window_t* terminal = window_of(0);
    CHECK(terminal && terminal->cols == 80 && terminal->w == W && terminal->h == 25 * 18 + 16);        /* wider than this screen */
    have[1].x0 = 3; have[1].x1 = 4; have[1].y0 = 5; have[1].y1 = 6;
    window_sync();
    CHECK(dx == 3 && dy == 5 && dw == 4 && dh == 6);
    close_all();
}

/* The kernel hears of a place once. */
static void test_tell(void) {
    window_reset(W, H);
    window_t *a = program_opens(1), *b = program_opens(2);
    told = 0;
    window_tell();
    CHECK(told == 2 && front == b->id && front_x == b->x + BORDER);
    window_tell();
    CHECK(told == 2);
    window_move(a, 50, 60);
    window_tell();
    CHECK(told == 3 && front == b->id);
    wm_activate(a->id);
    window_tell();
    CHECK(told == 5 && front == a->id && front_x == 50 + BORDER);
    close_all();
}

static void test_closing(void) {
    window_reset(W, H);
    window_t* win = program_opens(1);
    window_ask_close(win);
    CHECK(closed == win->id && !forced);
    window_ask_close(win);
    CHECK(forced);
    have[0].took++;                                 /* it took a key: it still works for its user */
    window_sync();
    window_ask_close(win);
    CHECK(!forced && !said[0]);
    answer = 1;
    window_ask_close(win);
    CHECK(said[0]);

    closed = 0;
    window_t* terminal = program_opens(0);
    window_ask_close(terminal);
    CHECK(!closed && terminal->minimized);
    close_all();
}

int main(void) {
    test_order();
    test_maximize();
    test_moves();
    test_sync();
    test_tell();
    test_closing();
    if (failed) return 1;
    printf("PASS aode windows (%d checks)\n", checks);
    return 0;
}
