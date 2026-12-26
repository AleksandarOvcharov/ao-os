/* Host test: /etc/aode.cfg, the desktop's icons and the taskbar. What they draw
 * goes to build/aode-host-test.ppm; what they call is recorded here. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "desktop/bar.h"
#include "fs.h"
#include "battery.h"
#include "keyboard.h"
#include "net.h"
#include "rtc.h"
#include "sound.h"
#include "system.h"
#include "utf8.h"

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
static char launched[128];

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
void rtc_read(rtc_time_t* t) { memset(t, 0, sizeof *t); t->hour = 9; t->minute = 41; t->day = 24; t->month = 12; t->year = 2026; }
static fs_file_info_t disk[80] = { { "snake.aob", 1, 1, 0 }, { "fm.aob", 1, 1, 0 }, { "wc.aob", 1, 1, 0 }, { "dir.aob", 0, 1, 1 },
    { ".aob", 1, 1, 0 }, { "a-name-that-is-much-too-long.aob", 1, 1, 0 }, { "paint.aob", 1, 1, 0 } };
static int disk_files = 7;
static fs_file_info_t root[] = { { "bin", 0, 1, 1 }, { "note.txt", 1, 1, 0 }, { "a dir", 0, 1, 1 } };
static fs_file_info_t folder[] = { { "Picture.BMP", 1, 1, 0 }, { "deep.txt", 1, 1, 0 }, { "hidden.aob", 1, 1, 0 },
    { "Моите снимки и други неща с дълго име.txt", 1, 1, 0 } };
static const char* place;
int fs_go(const char* dir) { place = strcmp(dir, "/bin") == 0 ? "bin" : strcmp(dir, "/a dir") == 0 ? "dir" : "root"; return 0; }
int fs_list(fs_file_info_t** files, int* count) {
    *files = *place == 'b' ? disk : *place == 'd' ? folder : root;
    *count = *place == 'b' ? disk_files : *place == 'd' ? 4 : 3;
    return 0;
}

static int bg;
int keyboard_bulgarian(void) { return bg; }
void keyboard_set_bulgarian(int on) { bg = on; }

static int battery;
static net_status_t net_status;
static net_config_t net_config;
int battery_present(void) { return battery; }
static int has_sound, volume = 70;
int sound_ready(void) { return has_sound; }
int sound_volume(void) { return volume; }
void sound_set_volume(int v) { volume = v < 0 ? 0 : v > 100 ? 100 : v; }
const net_status_t* net_get_status(void) { return &net_status; }
const net_config_t* net_get_config(void) { return &net_config; }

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
static uint32_t tip_under;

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
    CHECK(aode_config_save() == 0 && cfg_len == 27 && memcmp(cfg, "boot=1\ncolor=00A0F9\ndark=0\n", 27) == 0);
    config_is("dark=1\nboot=0\n", 0, C_DESKTOP);
    CHECK(aode_config.dark == 1 && aode_config_save() == 0 && memcmp(cfg + 20, "dark=1\n", 7) == 0);
    config_is("dark=2\n", 0, C_DESKTOP);
    CHECK(aode_config.dark == 0);
}

/* It changes softly, the white letters are there and nothing else is white, and
 * every piece is the same as in the whole. */
static void test_wallpaper(void) {
    static const uint32_t colors[] = { 0x000000, 0xFFFFFF, 0x808080, 0xFF0000, C_DESKTOP };
    for (unsigned k = 0; k < sizeof colors / sizeof colors[0]; k++) {
        aode_config.color = colors[k];
        for (int y = 0; y < H; y += 16) {
            canvas_t c = { screen + y * W, 0, y, W, 16 };
            wallpaper_draw(&c);
        }
        int most = 0;
        for (int y = 1; y < H; y++)
            for (int x = W * 95 / 100; x < W; x++)        /* right of the letters and their light */
                for (int s = 0; s < 24; s += 8) {
                    int here = screen[y * W + x] >> s & 255;
                    int up = abs(here - (int)(screen[(y - 1) * W + x] >> s & 255)), left = abs(here - (int)(screen[y * W + x - 1] >> s & 255));
                    if (up > most) most = up;
                    if (left > most) most = left;
                }
        CHECK(most <= 4);
    }
    int letters = 0, others = 0;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            if (screen[y * W + x] == 0xFFFFFF) {
                if (x > W / 2 && x < W * 95 / 100 && y > H * 3 / 10 && y < H * 7 / 10) letters++;
                else others++;
            }
    CHECK(letters > W * H / 200 && letters < W * H / 25 && !others);
    uint32_t corner = screen[0];                /* warm: red, then green, then blue */
    CHECK((corner >> 16) > 220 && (corner >> 16) > (corner >> 8 & 255) + 60);
    corner = screen[W * H - 1];                 /* dark and blue */
    CHECK((corner & 255) < 120 && (corner & 255) > (corner >> 8 & 255) + 25);
    uint32_t part[40 * 8];                      /* a piece is the same as in the whole */
    canvas_t c = { part, 401, 203, 40, 8 };
    wallpaper_draw(&c);
    for (int j = 0; j < 8; j++) CHECK(memcmp(part + j * 40, screen + (203 + j) * W + 401, 160) == 0);
    aode_config.color = C_DESKTOP;
}

static void test_desktop(void) {
    draw();
    canvas_t c = { screen, 0, 0, W, 60 };       /* the corners of an icon are see-through */
    static uint32_t wall[W * 60];
    memcpy(wall, screen, sizeof wall);
    wallpaper_draw(&c);
    CHECK(wall[12 * W + 32] == screen[12 * W + 32] && wall[12 * W + 79] == screen[12 * W + 79]);
    CHECK(wall[36 * W + 56] != screen[36 * W + 56]);
    int x = 56, y = 28;                 /* the first icon */
    CHECK(!click(x, y) && !launched[0]);
    draw();
    CHECK(screen[(12 + 51) * W + x] == C_TITLE);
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
    CHECK(screen[(12 + 51) * W + x] != C_TITLE);
}

/* What the click on a sign says is seen as a dark box over the desktop. */
static int tip_seen(void) { draw(); return screen[(H - TASKBAR_HEIGHT - 10) * W + W - 10] == mix_color(tip_under, C_BAR, 244); }

static void test_taskbar(void) {
    draw();
    tip_under = screen[(H - TASKBAR_HEIGHT - 10) * W + W - 10];
    int bar = H - TASKBAR_HEIGHT + 10;
    nwins = 2;
    wins[0] = (wm_info_t){ 4, "Terminal", "terminal", 0, 0 };
    wins[1] = (wm_info_t){ 7, "A window with a long title", "paint", 0, 1 };
    taskbar_tick();
    CHECK(damaged > 0);
    damaged = 0;
    taskbar_tick();
    CHECK(damaged == 0);                /* nothing changed */
    CHECK(click(260, bar) && activated == 4 && minimized == 0);
    CHECK(click(340, bar) && minimized == 7);
    CHECK(click(411, bar));             /* the empty part */

    taskbar_say("Not found: paint");                    /* until a click, which does its work too */
    CHECK(tip_seen());
    activated = 0;
    CHECK(click(260, bar) && activated == 4 && !tip_seen());

    CHECK(click(20, bar));              /* the menu: paint, snake, fm (no icon), Terminal, New terminal, Exit, Restart, Shut down */
    int top = H - TASKBAR_HEIGHT - 4 - 6 - 8 * 26;
    CHECK(mouse(1, 50, top + 35));
    draw();
    CHECK(screen[(top + 28) * W + 200] == C_BAR_LIT);
    FILE* f = fopen("build/aode-host-test.ppm", "wb");
    if (f) {
        fprintf(f, "P6 %d %d 255\n", W, H);
        for (int i = 0; i < W * H; i++) { fputc(screen[i] >> 16, f); fputc(screen[i] >> 8, f); fputc(screen[i], f); }
        fclose(f);
    }
    CHECK(click(50, top + 35) && strcmp(launched, "/bin/snake.aob") == 0);
    launched[0] = '\0';
    CHECK(!click(50, top + 35) && !launched[0]);        /* closed now */
    click(20, bar);
    CHECK(!click(400, 100));                            /* a click elsewhere closes it */
    CHECK(!click(50, top + 35) && !launched[0]);
    click(20, bar);
    CHECK(click(50, top + 2 * 26 + 5) && strcmp(launched, "/bin/fm.aob") == 0);
    click(20, bar);
    CHECK(click(50, top + 3 * 26 + 5) && shown == 1);
    click(20, bar);
    CHECK(click(50, top + 4 * 26 + 5) && opened == 1);
    click(20, bar);
    CHECK(click(50, top + 5 * 26 + 5) && quits == 1);
    click(20, bar);
    CHECK(click(50, top + 6 * 26 + 5) && then == system_reboot);
    click(20, bar);
    CHECK(click(50, top + 7 * 26 + 5) && then == system_shutdown);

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

static void type(const char* text) {
    for (uint32_t u; *text; ) { text += utf8_next(text, UTF8_MAX, &u); CHECK(menu_key((int)u)); }
}

static void test_search(void) {
    int bar = H - TASKBAR_HEIGHT + 10;
    CHECK(!menu_key('s'));                           /* closed: the key is for the window */
    launched[0] = '\0';
    click(100, bar);
    type("n\bSn\n");                                    /* any case, and only what has it */
    CHECK(strcmp(launched, "/bin/snake.aob") == 0 && !menu_is_open());
    click(100, bar);
    CHECK(!menu_query()[0]);                            /* empty again */
    type("a\n");                                        /* p-a-int before sn-a-ke, and nothing begins with it */
    CHECK(strcmp(launched, "/bin/paint.aob") == 0);
    click(100, bar);
    type("m\n");
    CHECK(strcmp(launched, "/bin/fm.aob") == 0);
    click(100, bar);
    for (int i = 0; i < 6; i++) CHECK(menu_key(KEY_UP));
    CHECK(menu_key('\n') && strcmp(launched, "/bin/fm.aob") == 0);
    click(100, bar);
    type("wc\n");                                       /* in the search, not in the menu */
    CHECK(strcmp(launched, "/bin/wc.aob") == 0);
    click(100, bar);
    type("note\n");
    CHECK(strcmp(launched, "/bin/notepad.aob \"/note.txt\"") == 0);
    click(100, bar);
    type("pict");                                       /* in a folder */
    draw();
    type("\n");
    CHECK(strcmp(launched, "/bin/paint.aob \"/a dir/Picture.BMP\"") == 0);
    click(100, bar);
    type("a dir\n");
    CHECK(strcmp(launched, "/bin/files.aob \"/a dir\"") == 0);
    click(100, bar);
    type("hidden\n");                                   /* a program that is elsewhere */
    CHECK(strcmp(launched, "\"/a dir/hidden.aob\"") == 0);
    click(100, bar);
    type("two \"words\n");
    CHECK(strcmp(launched, "/bin/browser.aob \"two words\"") == 0);
    click(100, bar);
    for (int i = 0; i < 100; i++) type("x");
    draw();
    CHECK(strlen(menu_query()) == 77);
    type("\x1B");
    click(100, bar);
    type("сна\n");                                      /* the keys of "sna" with the Bulgarian keyboard */
    CHECK(strcmp(launched, "/bin/snake.aob") == 0);
    click(100, bar);
    type("сНИМки\b\bК\n");                              /* in any case; Backspace takes a whole letter */
    CHECK(strcmp(launched, "/bin/notepad.aob \"/a dir/Моите снимки и други неща с дълго име.txt\"") == 0);
    click(100, bar);
    for (int i = 0; i < 100; i++) type("я");
    draw();
    CHECK(strlen(menu_query()) == 78 && utf8_ok(menu_query(), 78));
    type("\x1B");
    click(100, bar);
    type("снимк");                                      /* its name is cut in the menu */
    draw();
    launched[0] = '\0';
    type("\x1B");
    CHECK(!menu_is_open() && !launched[0] && !menu_key('x'));
}

static void test_hover(void) {
    int bar = H - TASKBAR_HEIGHT + 10;
    mouse(1, 300, 200);
    mouse(1, 20, bar);
    CHECK(menu_is_open());
    mouse(1, 60, bar - 30);                             /* over the gap into the menu */
    CHECK(menu_is_open());
    mouse(1, 400, 200);
    CHECK(!menu_is_open());
    mouse(1, 20, bar);
    click(20, bar);                                     /* a click makes it stay */
    mouse(1, 400, 200);
    CHECK(menu_is_open());
    mouse(1, 20, bar);
    click(20, bar);
    mouse(1, 21, bar);                                  /* closed, and the pointer is still there */
    CHECK(!menu_is_open());
    mouse(1, 400, 200);
    mouse(1, 20, bar);
    type("s");                                          /* a key too */
    mouse(1, 400, 200);
    CHECK(menu_is_open());
    type("\x1B");

    strcpy(disk[1].name, "MyGame.AOB");                 /* a new program on the disk */
    click(100, bar);
    type("mygame\n");
    CHECK(strcmp(launched, "/bin/MyGame.AOB") == 0);
    for (disk_files = 0; disk_files < 80; disk_files++) {
        disk[disk_files] = (fs_file_info_t){ "p00.aob", 1, 1, 0 };
        disk[disk_files].name[1] = (char)('0' + disk_files / 10);
        disk[disk_files].name[2] = (char)('0' + disk_files % 10);
    }
    click(20, bar);                                     /* more than fit: the last items are still there */
    draw();
    int before = quits;
    click(50, H - TASKBAR_HEIGHT - 4 - 6 - 13 - 2 * 26);
    CHECK(quits == before + 1 && !menu_is_open());
}

static void test_tray(void) {
    int bar = H - TASKBAR_HEIGHT + 10, x = tray_x();
    draw();
    tip_under = screen[(H - TASKBAR_HEIGHT - 10) * W + W - 10];     /* another color since then */
    CHECK(!tip_seen());
    CHECK(click(x + 10, bar) && tip_seen() && bg);
    CHECK(click(x + 10, bar) && tip_seen() && !bg);     /* and back */
    bg = 1;                                             /* Alt+Shift */
    damaged = 0;
    taskbar_tick();
    CHECK(damaged && tip_seen());
    bg = 0;
    taskbar_tick();
    CHECK(!click(300, 200) && !tip_seen());
    for (int i = 1; i < 4; i++) {
        CHECK(click(x + (i ? 36 + 30 * (i - 1) : 0) + 10, bar) && tip_seen());
        CHECK(click(x + (i ? 36 + 30 * (i - 1) : 0) + 10, bar) && !tip_seen());       /* again: gone */
    }
    click(x + 80, bar);
    CHECK(!click(300, 200) && !tip_seen());             /* and by a click elsewhere */

    CHECK(!mouse(2, W - 20, H - TASKBAR_HEIGHT - 20) && volume == 70);  /* no sound: nothing to click on */
    has_sound = 1;
    taskbar_tick();
    CHECK(click(x + 106, bar) && tip_seen());
    CHECK(click(W - 10, H - TASKBAR_HEIGHT - 20) && volume == 100 && tip_seen());
    CHECK(click(W - 240, H - TASKBAR_HEIGHT - 20) && volume == 0);
    CHECK(click(W - 4 - 120, H - TASKBAR_HEIGHT - 20) && volume == 50);
    CHECK(!click(W - 4 - 250, H - TASKBAR_HEIGHT - 20) && volume == 50 && !tip_seen());
    damaged = 0; volume = 55;                           /* a key */
    taskbar_tick();
    CHECK(damaged == 1);

    net_status.driver = NET_DRIVER_NE2000;              /* a guessed address is no connection */
    net_config.configured = net_config.guessed = 1;
    net_config.ip = 0x0A00020F;
    ticks += 100;
    damaged = 0;
    taskbar_tick();
    CHECK(damaged == 0);
    net_config.guessed = 0;
    ticks += 100;
    taskbar_tick();
    CHECK(damaged == 1);
    net_config.ip = 0xFFFFFFFF;                         /* the longest address fits */
    CHECK(click(x + 36 + 30 + 10, bar) && tip_seen());
    battery = 1;
    taskbar_init(W, H);
    CHECK(click(x + 46, bar) && tip_seen());
}

int main(void) {
    test_config();
    desktop_init(W, H);
    taskbar_init(W, H);
    test_wallpaper();
    test_desktop();
    test_taskbar();
    test_search();
    test_hover();
    test_tray();
    if (failed) return 1;
    printf("PASS aode (%d checks)\n", checks);
    return 0;
}
