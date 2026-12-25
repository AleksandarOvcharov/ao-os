/* weather.aob [city] [http://server]: the weather now and for six days, from open-meteo.com. Type a city and
 * press Enter; it is remembered in weather.txt in the user's folder. Ctrl+R asks again. server: one of your own with the same answers. */
#include "aoui.h"
#include "net/net.h"                    /* the browser's */
#include "weather.h"
#include "shared/dates.h"

#define FILE_NAME "weather.txt"
#define SKY_Y 46
#define SKY_H 128
#define FOOT  24

static char typed[41], city[41], place[64], status[128];
static char server[128];                /* or empty: open-meteo.com */
static weather_t weather;
static int known;                       /* weather has something */
static ui_button_t show = { 0, 11, 0, "Show" };

static void disc(int cx, int cy, int r, uint32_t color) {
    for (int y = -r; y <= r; y++) {
        int x = 0;
        while ((x + 1) * (x + 1) + y * y <= r * r) x++;
        ao_fill_rect(cx - x, cy + y, 2 * x + 1, 1, color);
    }
}

static void cloud(int x, int y, int s, uint32_t color) {        /* s: its width */
    disc(x + s * 25 / 100, y + s * 38 / 100, s * 18 / 100, color);
    disc(x + s * 48 / 100, y + s * 27 / 100, s * 26 / 100, color);
    disc(x + s * 74 / 100, y + s * 37 / 100, s * 19 / 100, color);
    ao_fill_rect(x + s * 25 / 100, y + s * 38 / 100, s / 2, s * 18 / 100 + 1, color);
}

static void sun(int cx, int cy, int r) {
    static const signed char rays[8][2] = { { 10, 0 }, { 7, 7 }, { 0, 10 }, { -7, 7 }, { -10, 0 }, { -7, -7 }, { 0, -10 }, { 7, -7 } };
    for (int i = 0; i < 8; i++)
        for (int k = 14; k <= 18; k++) disc(cx + rays[i][0] * r * k / 100, cy + rays[i][1] * r * k / 100, r / 9, 0xFFC828);
    disc(cx, cy, r, 0xFFC828);
    disc(cx - r / 8, cy - r / 8, r * 7 / 10, 0xFFDC60);
}

/* The weather in s * s pixels. */
static void picture(int x, int y, int s, int kind) {
    if (kind == SUN) { sun(x + s / 2, y + s / 2, s * 26 / 100); return; }
    if (kind == FEW_CLOUDS) sun(x + s * 36 / 100, y + s * 36 / 100, s * 20 / 100);
    int top = y + s * (kind == FEW_CLOUDS ? 38 : 18) / 100;
    cloud(x + s * 6 / 100, top, s * 88 / 100, kind == STORM ? 0x8A94AC : kind == CLOUDS || kind == RAIN ? 0xC4CCDC : 0xEEF2F8);
    for (int i = 0; i < 3; i++) {
        int dx = x + s * (28 + i * 20) / 100, dy = y + s * (74 + i % 2 * 6) / 100, r = s / 24 + 1;
        if (kind == RAIN) for (int k = 0; k < s / 7; k++) ao_fill_rect(dx - k / 3, dy + k, r, 1, 0x58B0FF);
        if (kind == SNOW) disc(dx, dy + s / 16, r, 0xFFFFFF);
        if (kind == FOG) ao_fill_rect(x + s * (12 + i * 5) / 100, y + s * (70 + i * 9) / 100, s * 70 / 100, r, 0xC4CCDC);
    }
    if (kind == STORM) for (int k = 0; k < s * 26 / 100; k++) ao_fill_rect(x + s / 2 - k / 3 + (k > s * 13 / 100 ? s / 12 : 0), y + s * 66 / 100 + k, s / 14 + 1, 1, 0xFFD030);
}

static void add(char* out, const char* s) { ao_strcpy(out + ao_strlen(out), s); }
static void add_number(char* out, int v) { ao_itoa(v, out + ao_strlen(out)); }

static void add_tenths(char* out, int v) {
    if (v < 0) { add(out, "-"); v = -v; }
    add_number(out, v / 10);
    add(out, ".");
    add_number(out, v % 10);
}

static void draw_field(void) {
    char text[44];
    ao_strcpy(text, typed);
    add(text, "_");
    ui_box(56, 11, 41 * 8 + 12, 24, 1);
    ui_text(62, 15, typed[0] || !city[0] ? text : city, 41, typed[0] || !city[0] ? UI_TEXT : UI_COLOR(0x7A8296, 0x9AA1B5), UI_PAPER);
}

static void draw_status(void) { ui_text(10, ui_h - FOOT + 4, status, (ui_w - 20) / 8, UI_TEXT, UI_FACE); }

static void say(const char* s) {
    int n = 0;
    for (; s[n] && n < (int)sizeof status - 1; n++) status[n] = s[n];
    status[n] = '\0';
    draw_status();
}

static void draw(void) {
    char text[80];
    uint32_t sky = UI_COLOR(0x2C68C0, 0x1C3054), back = UI_FACE;
    ao_fill_rect(0, 0, ui_w, ui_h, back);
    ao_draw_text(12, 15, "City", UI_TEXT, back);
    draw_field();
    ui_draw_button(&show);
    draw_status();
    ao_fill_rect(10, SKY_Y, ui_w - 20, SKY_H, sky);
    if (!known) {
        ao_draw_text(30, SKY_Y + 56, "Type a city above and press Enter.", 0xFFFFFF, sky);
        return;
    }
    picture(26, SKY_Y + 12, 104, weather_kind(weather.code));
    ao_draw_text(156, SKY_Y + 22, place, 0xFFFFFF, sky);
    text[0] = '\0';
    add_tenths(text, weather.now);
    add(text, " \xB0" "C   ");
    add(text, weather_name(weather.code));
    ao_draw_text(156, SKY_Y + 50, text, 0xFFFFFF, sky);
    ao_strcpy(text, "Wind ");
    add_tenths(text, weather.wind);
    add(text, " km/h   Humidity ");
    add_number(text, weather.wet);
    add(text, " %");
    ao_draw_text(156, SKY_Y + 78, text, 0xD4E2FA, sky);

    int w = (ui_w - 20) / DAYS, top = SKY_Y + SKY_H + 8;
    for (int i = 0; i < weather.days; i++) {
        int x = 10 + i * w, y, m, d;
        ui_box(x, top, w - 4, 148, 1);
        if (date_read(weather.day[i].date, &y, &m, &d)) {
            text[0] = '\0';
            for (int k = 0; k < 3; k++) { text[k] = date_day(date_weekday(y, m, d))[k]; text[k + 1] = '\0'; }
            add(text, " ");
            add_number(text, d);
            ao_draw_text(x + (w - 4 - 8 * (int)ao_strlen(text)) / 2, top + 8, text, UI_TEXT, UI_PAPER);
        }
        ao_fill_rect(x + (w - 60) / 2, top + 30, 56, 56, sky);
        picture(x + (w - 60) / 2 + 2, top + 32, 52, weather_kind(weather.day[i].code));
        text[0] = '\0';
        add_number(text, whole(weather.day[i].low));
        add(text, "\xB0 ");
        add_number(text, whole(weather.day[i].high));
        add(text, "\xB0");
        ao_draw_text(x + (w - 4 - 8 * (int)ao_strlen(text)) / 2, top + 96, text, UI_TEXT, UI_PAPER);
        if (weather.day[i].rain < 0) continue;
        ao_strcpy(text, "rain ");
        add_number(text, weather.day[i].rain);
        add(text, "%");
        ao_draw_text(x + (w - 4 - 8 * (int)ao_strlen(text)) / 2, top + 120, text, UI_COLOR(0x2060C0, 0x7CB0FF), UI_PAPER);
    }
}

static int stopped(int bytes) { (void)bytes; return ui_closing || ao_getkey() == 27; }

static char body[RAW_MAX + 1];

/* Asks for path. 1 if the answer is in body, as text. */
static int ask(const char* host, const char* path) {
    static char url[URL_MAX];
    const char *why = 0, *data = 0;
    reply_t reply = { "", 0, 0 };
    if (ao_strlen(server[0] ? server : host) + ao_strlen(path) >= sizeof url) return 0;
    ao_strcpy(url, server[0] ? server : host);
    add(url, path);
    say("Asking...");
    int n = fetch(url, "", &data, body, &reply, stopped, &why);
    if (n < 0 || reply.status != 200) { say(why ? why : "The weather service gave no answer."); return 0; }
    int size = utf8_to_cp1251(body, n, 1);
    body[size < 0 ? n : size] = '\0';
    return 1;
}

static void load(void) {
    static char path[512], name[128];
    char found[64], where[64], *p;
    weather_t now;
    int cyrillic = 0;
    for (const char* c = city; *c; c++) cyrillic |= (unsigned char)*c >= 0xC0;
    int size = cp1251_to_utf8(city, (int)ao_strlen(city), name);        /* at most three times 40 */
    name[size] = '\0';
    ao_strcpy(path, "/v1/search?count=1&format=json&name=");
    p = path + ao_strlen(path);
    for (const unsigned char* c = (const unsigned char*)name; *c; c++) {
        *p++ = '%';
        *p++ = "0123456789ABCDEF"[*c >> 4];
        *p++ = "0123456789ABCDEF"[*c & 15];
    }
    ao_strcpy(p, cyrillic ? "&language=bg" : "&language=en");
    if (!ask("https://geocoding-api.open-meteo.com", path)) return;
    if (!weather_place(body, found, where)) { say("There is no city with this name."); return; }
    ao_strcpy(path, "/v1/forecast?");
    add(path, where);
    add(path, "&current=temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m&daily=weather_code,temperature_2m_max,"
              "temperature_2m_min,precipitation_probability_max&timezone=auto&forecast_days=6");
    if (!ask("https://api.open-meteo.com", path)) return;
    if (!weather_read(body, &now)) { say("The weather service gave no answer that makes sense."); return; }
    weather = now;
    known = 1;
    ao_strcpy(place, found);
    ao_write_file(FILE_NAME, name, (uint32_t)size);
    say("Weather data by Open-Meteo.com");
}

static void look_up(void) {
    if (typed[0]) ao_strcpy(city, typed);
    typed[0] = '\0';
    if (!city[0]) return;
    draw_field();
    load();
}

static int is_address(const char* s) {
    for (const char* with = "http://"; *with; ) if (*s++ != *with++) return 0;
    return 1;
}

AO_NEEDS(AO_READ | AO_WRITE | AO_NET);

void _start(void) {
    if (ui_open("Weather", 560, SKY_Y + SKY_H + 164 + FOOT, draw) != 0) ao_exit(1);
    show.x = 56 + 41 * 8 + 22;
    show.w = ui_label_w(show.label);
    for (int i = 1; i < ao_argc(); i++) {
        const char* word = ao_argv(i);
        size_t n = ao_strlen(city);
        if (is_address(word)) { if (ao_strlen(word) < sizeof server) ao_strcpy(server, word); continue; }
        if (n + ao_strlen(word) + 2 > sizeof city) continue;
        if (n) city[n++] = ' ';
        ao_strcpy(city + n, word);
    }
    ao_chdir("");
    if (!city[0]) {
        char text[128];
        int fd = ao_open(FILE_NAME), n = fd < 0 ? 0 : ao_read(fd, text, sizeof text - 1), size;
        ao_close(fd);
        if (n < 0) n = 0;
        if ((size = utf8_to_cp1251(text, n, 1)) >= 0) n = size;
        for (int i = 0; i < n && i < (int)sizeof city - 1 && cp1251_is_text((unsigned char)text[i]); i++) { city[i] = text[i]; city[i + 1] = '\0'; }
    }
    draw();
    look_up();
    for (;;) {
        draw();
        ui_event_t e;
        ui_wait(&e);
        if (e.type == UI_CLOSE) break;
        if (ui_clicked(&e, &show) || (e.type == UI_KEY && (e.key == '\n' || e.key == UI_CTRL('r')))) look_up();
        else if (e.type == UI_KEY) ui_line_key(typed, sizeof typed, e.key);
    }
    ao_exit(0);
}
