/* Host test: /aode.cfg, the desktop's icons and the taskbar. What they draw
 * goes to build/aode-host-test.ppm; what they call is recorded here. */
#include <stdio.h>
#include <string.h>
#include "aode_internal.h"
#include "aob.h"
#include "apps.h"
#include "keyboard.h"
#include "rtc.h"
#include "system.h"

#define W 640
#define H 480

static int checks, failed;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failed++; } } while (0)

/* The rest of the kernel */
static char cfg[1024];
static int cfg_len = -1;
static uint32_t ticks = 1000;
static wm_info_t wins[MAX_WINDOWS];
static int nwins, activated, minimized, quits, damaged;
static char launched[64];
static uint8_t font[4096];

static int disk_busy;
int fs_try_lock(void) { return !disk_busy; }
void fs_lock(void) { CHECK(!disk_busy); }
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
uint32_t timer_get_ticks(void) { return ticks; }
static int bg;
int keyboard_bulgarian(void) { return bg; }
void keyboard_set_bulgarian(int on) { bg = on; }
void rtc_read(rtc_time_t* t) { memset(t, 0, sizeof *t); t->hour = 9; t->minute = 41; }
const uint8_t* gfx_font(void) { return font; }
static const aob_header_t window = { .flags = AOB_FLAG_WINDOW }, text;
#define FILE_OF(h) (const unsigned char*)&h, sizeof h
const app_t apps[] = { { "fm.aob", FILE_OF(text) }, { "paint.aob", FILE_OF(window) }, { "snake.aob", FILE_OF(window) }, { "wc.aob", FILE_OF(text) } };
const int app_count = 4;

int wm_list(wm_info_t* out, int max) { (void)max; memcpy(out, wins, sizeof wins[0] * (size_t)nwins); return nwins; }
void wm_activate(int id) { activated = id; }
void wm_minimize(int id) { minimized = id; }
void aode_launch(const char* cmd) { strcpy(launched, cmd); }
void aode_damage(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; damaged++; }
void aode_quit(void) { quits++; }
static void (*then)(void);
void aode_quit_then(void (*f)(void)) { then = f; }
void system_reboot(void) {}
void system_shutdown(void) { quits = 0; }
static int shown, opened;
void termwin_show(void) { shown++; }
void termwin_new(void) { opened++; }

static uint32_t screen[W * H];

/* In strips, as compose.c does; twice, to see that drawing changes nothing. */
static void draw(void) {
    static uint32_t first[W * H];
    for (int round = 0; round < 2; round++) {
        for (int y = 0; y < H; y += 16) {
            canvas_t c = { screen + y * W, 0, y, W, 16 };
            desktop_draw(&c);
            taskbar_draw(&c);
        }
        if (round == 0) memcpy(first, screen, sizeof first);
    }
    CHECK(memcmp(first, screen, sizeof first) == 0);
}

static int mouse(int type, int x, int y) {
    mouse_event_t e = { type, x, y, x / 8, y / 16, type == 2, type == 1 ? 0 : 1 };
    int mine = taskbar_mouse(&e);
    if (!mine) desktop_mouse(&e);
    return mine;
}
static int click(int x, int y) { int r = mouse(2, x, y); mouse(3, x, y); return r; }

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
    CHECK(aode_config_save() == 0 && cfg_len == 20 && memcmp(cfg, "boot=1\ncolor=00A0F9\n", 20) == 0);
    config_is("boot=0\n", 0, C_DESKTOP);
}

static void test_desktop(void) {
    draw();
    CHECK(screen[0] == C_DESKTOP);
    int x = 56, y = 28;                 /* the first icon */
    CHECK(!click(x, y) && !launched[0]);
    draw();
    CHECK(screen[(12 + 37) * W + x] == C_TITLE);
    ticks += 20;
    click(x, y);
    CHECK(strcmp(launched, "/bin/files.aob") == 0);
    launched[0] = '\0';
    click(x, y);                        /* a third click starts nothing */
    CHECK(!launched[0]);
    ticks += 200;
    click(x, y);                        /* too slow */
    CHECK(!launched[0]);
    ticks += 10;
    click(x, y + 72);                   /* another icon */
    CHECK(!launched[0]);
    click(400, 200);
    draw();
    CHECK(screen[(12 + 37) * W + x] == C_DESKTOP);
}

static void test_taskbar(void) {
    int bar = H - TASKBAR_HEIGHT + 10;
    nwins = 2;
    wins[0] = (wm_info_t){ 4, "Terminal", 0, 0 };
    wins[1] = (wm_info_t){ 7, "A window with a long title", 0, 1 };
    taskbar_tick();
    CHECK(damaged > 0);
    damaged = 0;
    taskbar_tick();
    CHECK(damaged == 0);                /* nothing changed */
    CHECK(click(80, bar) && activated == 4 && minimized == 0);
    CHECK(click(240, bar) && minimized == 7);
    CHECK(click(500, bar));             /* the empty part */

    taskbar_say("Not found: paint");
    activated = minimized = 0;
    CHECK(click(80, bar) && activated == 0);            /* a click takes the text away, and does no more */
    CHECK(click(80, bar) && activated == 4);
    taskbar_say("Not found: paint");
    draw();
    damaged = 0;
    ticks += 299;
    taskbar_tick();
    CHECK(damaged == 0);
    ticks++;
    activated = 0;
    taskbar_tick();
    CHECK(click(80, bar) && activated == 4);            /* gone after three seconds */

    CHECK(click(20, bar));              /* the menu: paint, snake, fm, Terminal, New terminal, Exit, Restart, Shut down */
    int top = H - TASKBAR_HEIGHT - 8 * 20 - 3;
    CHECK(mouse(1, 50, top + 5));
    draw();
    CHECK(screen[(top + 2) * W + 100] == C_TITLE);
    FILE* f = fopen("build/aode-host-test.ppm", "wb");
    if (f) {
        fprintf(f, "P6 %d %d 255\n", W, H);
        for (int i = 0; i < W * H; i++) { fputc(screen[i] >> 16, f); fputc(screen[i] >> 8, f); fputc(screen[i], f); }
        fclose(f);
    }
    CHECK(click(50, top + 5) && strcmp(launched, "/bin/paint.aob") == 0);
    launched[0] = '\0';
    CHECK(!click(50, top + 25) && !launched[0]);        /* closed now */
    click(20, bar);
    CHECK(!click(400, 100));                            /* a click elsewhere closes it */
    CHECK(!click(50, top + 25) && !launched[0]);
    click(20, bar);
    CHECK(click(50, top + 45) && strcmp(launched, "/bin/fm.aob") == 0);
    click(20, bar);
    CHECK(click(50, top + 65) && shown == 1);
    click(20, bar);
    CHECK(click(50, top + 85) && opened == 1);
    click(20, bar);
    CHECK(click(50, top + 105) && quits == 1);
    click(20, bar);
    CHECK(click(50, top + 125) && then == system_reboot);
    click(20, bar);
    CHECK(click(50, top + 145) && then == system_shutdown);

    menu_show(1);                                       /* by keyboard */
    launched[0] = '\0';
    menu_key('\n');
    CHECK(menu_is_open() && !launched[0]);              /* nothing is chosen yet */
    menu_key('x');
    menu_key(KEY_DOWN);
    menu_key(KEY_DOWN);
    menu_key('\n');
    CHECK(!menu_is_open() && strcmp(launched, "/bin/snake.aob") == 0);
    menu_show(1);
    menu_key(KEY_UP);                                   /* the last one, and around */
    menu_key(KEY_DOWN);
    menu_key('\n');
    CHECK(strcmp(launched, "/bin/paint.aob") == 0);
    menu_show(1);
    menu_key(27);
    CHECK(!menu_is_open());

    strcpy(cfg, "color=FFFFFF\n");
    cfg_len = 13;
    damaged = 0;
    taskbar_tick();
    CHECK(aode_config.color != 0xFFFFFF);               /* not before a second has passed */
    disk_busy = 1;
    ticks += 100;
    taskbar_tick();
    CHECK(aode_config.color != 0xFFFFFF);               /* and not by waiting for a busy disk */
    disk_busy = 0;
    ticks += 100;
    taskbar_tick();
    CHECK(aode_config.color == 0xFFFFFF && damaged == 1);
}

int main(void) {
    for (int i = 33 * 16; i < 127 * 16; i++) font[i] = i % 16 > 3 && i % 16 < 12 ? 0x7C : 0;     /* a block per letter */
    test_config();
    desktop_init(W, H);
    taskbar_init(W, H);
    test_desktop();
    test_taskbar();
    if (failed) return 1;
    printf("PASS aode (%d checks)\n", checks);
    return 0;
}
