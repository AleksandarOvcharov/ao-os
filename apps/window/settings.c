/* settings.aob: the desktop's settings, kept in /etc/aode.cfg. The desktop sees a change within a second. */
#include "aoui.h"

#define CONFIG "/etc/aode.cfg"
#define CELL 44

static const uint32_t colors[] = {
    0x2458E8, 0x000080, 0x5030D0, 0x3A6EA5, 0x008080, 0x008000,
    0x800000, 0x800080, 0x804000, 0x808080, 0xC0C0C0, 0x000000,
};
#define COLORS (int)(sizeof colors / sizeof colors[0])

static uint32_t color = 0x2458E8;
static int boot, dark;

static int hex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    c |= 0x20;
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

/* 1 and the value if s starts with six hex digits and ends there. */
static int parse_color(const char* s, uint32_t* out) {
    uint32_t v = 0;
    int i = 0;
    for (; i < 6 && hex(s[i]) >= 0; i++) v = v << 4 | (uint32_t)hex(s[i]);
    if (i < 6 || (s[6] && s[6] != '\n' && s[6] != '\r')) return 0;
    *out = v;
    return 1;
}

static int starts(const char* s, const char* with) {
    while (*with) if (*s++ != *with++) return 0;
    return 1;
}

static void load(void) {
    char text[512];
    int fd = ao_open(CONFIG), n = fd < 0 ? 0 : ao_read(fd, text, sizeof text - 1);
    ao_close(fd);
    text[n > 0 ? n : 0] = '\0';
    for (const char* p = text; *p; ) {
        if (starts(p, "boot=")) boot = p[5] == '1';
        if (starts(p, "dark=")) dark = p[5] == '1';
        if (starts(p, "color=")) parse_color(p + 6, &color);
        while (*p && *p != '\n') p++;
        if (*p) p++;
    }
}

static void hex_text(char* out) {
    for (int i = 0; i < 6; i++) out[i] = "0123456789ABCDEF"[color >> (20 - 4 * i) & 15];
    out[6] = '\0';
}

static void save(void) {
    char text[] = "boot=0\ncolor=000000\ndark=0\n";
    if (boot) text[5] = '1';
    hex_text(text + 13);
    text[19] = '\n';
    if (dark) text[25] = '1';
    if (ao_write_file(CONFIG, text, sizeof text - 1) != 0) ui_message("The settings could not be saved.", "OK");
}

static ui_button_t other = { 16, 140, 0, "Other color..." };

static int cell_x(int i) { return 16 + i % 6 * CELL; }
static int cell_y(int i) { return 40 + i / 6 * CELL; }

static void check(int y, int on, const char* text) {
    ui_box(16, y, 16, 16, 1);
    ao_fill_rect(17, y + 1, 14, 14, UI_PAPER);
    if (on) ao_draw_text(20, y, "x", UI_TEXT, UI_PAPER);
    ao_draw_text(40, y, text, UI_TEXT, UI_FACE);
}

static void draw(void) {
    char now[8];
    ao_fill_rect(0, 0, ui_w, ui_h, UI_FACE);
    ao_draw_text(16, 14, "Color of the desktop", UI_TEXT, UI_FACE);
    for (int i = 0; i < COLORS; i++) {
        if (colors[i] == color) ao_fill_rect(cell_x(i) - 3, cell_y(i) - 3, CELL - 2, CELL - 2, UI_SELECT);
        ui_box(cell_x(i), cell_y(i), CELL - 8, CELL - 8, 1);
        ao_fill_rect(cell_x(i) + 1, cell_y(i) + 1, CELL - 10, CELL - 10, colors[i]);
    }
    ui_draw_button(&other);
    hex_text(now);
    ao_draw_text(other.x + other.w + 12, other.y + 4, now, UI_TEXT, UI_FACE);

    check(184, boot, "Start the desktop at boot");
    check(212, dark, "Dark windows");
}

AO_NEEDS(AO_READ | AO_WRITE);

void _start(void) {
    if (ui_open("Settings", 296, 244, draw) != 0) ao_exit(1);
    other.w = ui_label_w(other.label);
    load();
    for (;;) {
        draw();
        ui_event_t e;
        ui_wait(&e);
        if (e.type == UI_CLOSE) break;
        for (int i = 0; i < COLORS; i++)
            if (ui_hit(&e, cell_x(i), cell_y(i), CELL - 8, CELL - 8)) { color = colors[i]; save(); }
        if (ui_clicked(&e, &other)) {
            char text[8];
            hex_text(text);
            if (ui_ask("Color as RRGGBB (hexadecimal):", text, 7)) {
                if (parse_color(text, &color)) save();
                else ui_message("That is not a color.", "OK");
            }
        }
        if (ui_hit(&e, 16, 180, 240, 24) || (e.type == UI_KEY && e.key == ' ')) { boot = !boot; save(); }
        if (ui_hit(&e, 16, 208, 240, 24) || (e.type == UI_KEY && cp1251_latin(e.key) == 'd')) { dark = !dark; save(); }
    }
    ao_exit(0);
}
