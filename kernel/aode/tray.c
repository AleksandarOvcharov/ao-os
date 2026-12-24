/* The right end of the bar: language, battery, network, sound, and the clock with the date and a calendar.
 * It shows only what the system knows; a click on a sign says it in words. */
#include "bar.h"
#include "battery.h"
#include "net.h"
#include "rtc.h"
#include "string.h"

#define SIGN_W  30
#define LANG_W  36
#define CLOCK_W 100
#define TIP_H   52

enum { LANGUAGE, BATTERY, NETWORK, SOUND, SIGNS, NEWS };

static int screen_w, bar_y, has_battery, online;
static int tip;                         /* the sign that is told about, NEWS, or -1 */
static rtc_time_t today;
static int calendar, month, year;       /* it is open, and what it shows: 1..12 */
static char tip_text[2][40];
static char clock_text[6], date_text[11];

int tray_x(void) { return screen_w - CLOCK_W - LANG_W - 3 * SIGN_W; }

void tray_init(int width, int y) {
    screen_w = width;
    bar_y = y;
    tip = -1;
    calendar = 0;
    layout_init();
    has_battery = battery_present();
    online = 0;
    clock_text[0] = date_text[0] = '\0';
}

static int sign_x(int sign) { return tray_x() + (sign ? LANG_W + (sign - 1) * SIGN_W : 0); }

static int tip_w(void) {
    size_t a = strlen(tip_text[0]), b = strlen(tip_text[1]);
    return (int)(a > b ? a : b) * 9 + 24;
}

static void damage_tip(void) { if (tip >= 0) aode_damage(screen_w - 4 - tip_w(), bar_y - 4 - TIP_H, tip_w(), TIP_H); }

static void two_digits(char* out, int n) { out[0] = (char)('0' + n / 10); out[1] = (char)('0' + n % 10); }

/* "Address 10.0.2.15" */
static void address(char* out, uint32_t ip) {
    strcpy(out, "Address ");
    out += 8;
    for (int shift = 24; shift >= 0; shift -= 8) {
        int n = (int)(ip >> shift & 255);
        if (n >= 100) *out++ = (char)('0' + n / 100);
        if (n >= 10) *out++ = (char)('0' + n / 10 % 10);
        *out++ = (char)('0' + n % 10);
        *out++ = shift ? '.' : '\0';
    }
}

static void tell(const char* first, const char* second) {
    strcpy(tip_text[0], first);
    strcpy(tip_text[1], second);
}

static void write_tip(void) {
    if (tip == LANGUAGE) tell(layout_bulgarian() ? "Keyboard: Bulgarian (phonetic)" : "Keyboard: English (US)", "Alt+Shift or a click changes it.");
    else if (tip == BATTERY && has_battery) tell("This computer has a battery.", "Its charge cannot be read yet.");
    else if (tip == BATTERY) tell("No battery found", "Runs on mains power.");
    else if (tip == SOUND) tell("No sound", "There is no sound driver yet.");
    else if (online) {
        tell("Network: connected by cable", "");
        address(tip_text[1], net_get_config()->ip);
    } else if (net_get_status()->driver == NET_DRIVER_NONE) tell("Network: not connected", "No supported network card.");
    else tell("Network: not connected", "The network does not answer.");
}

void tray_tell(const char* first, const char* second) {
    tray_press(-1);
    damage_tip();
    tip = NEWS;
    tell(first, second);
    damage_tip();
}

/* ── The calendar ───────────────────────────────────────────────────────── */

#define DAY_W 34
#define DAY_H 24
#define CAL_W (7 * DAY_W + 20)
#define CAL_H (6 * DAY_H + 72)

static int cal_x(void) { return screen_w - 4 - CAL_W; }
static int cal_y(void) { return bar_y - 4 - CAL_H; }

static void damage_calendar(void) { aode_damage(cal_x(), cal_y(), CAL_W, CAL_H); }

static int leap(int y) { return y % 4 == 0 && (y % 100 != 0 || y % 400 == 0); }

static int days_in(int m, int y) { return m == 2 ? 28 + leap(y) : 30 + ((m + m / 8) & 1); }

/* 0: Monday */
static int weekday(int d, int m, int y) {
    if (m < 3) { m += 12; y--; }
    return (d + (13 * (m + 1)) / 5 + y + y / 4 - y / 100 + y / 400 + 5) % 7;
}

int tray_calendar(int x, int y) {
    if (!calendar || x < cal_x() || x >= cal_x() + CAL_W || y < cal_y() || y >= cal_y() + CAL_H) return 0;
    if (y >= cal_y() + 34) return 1;
    int by = x < cal_x() + 40 ? -1 : x >= cal_x() + CAL_W - 40 ? 1 : 0;
    if (!by) { month = today.month; year = today.year; }        /* the name of the month: back to today */
    else if (by < 0 ? year > 1900 || month > 1 : year < 2200) {
        month += by;
        if (month == 0) { month = 12; year--; }
        if (month == 13) { month = 1; year++; }
    }
    damage_calendar();
    return 1;
}

static void draw_calendar(canvas_t* c) {
    static const char* const names[] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };
    int x = cal_x() + 10, y = cal_y(), first = weekday(1, month, year);
    char title[20], n[3] = "";
    canvas_tint(c, cal_x(), y, CAL_W, CAL_H, C_BAR, 250);
    strcpy(title, names[month - 1]);
    size_t len = strlen(title);
    title[len] = ' ';
    two_digits(title + len + 1, year / 100);
    two_digits(title + len + 3, year % 100);
    title[len + 5] = '\0';
    canvas_letters(c, cal_x() + (CAL_W - 9 * (int)strlen(title)) / 2, y + 10, title, C_BAR_TEXT);
    canvas_letters(c, x + 10, y + 10, "<", C_BAR_TEXT);
    canvas_letters(c, cal_x() + CAL_W - 30, y + 10, ">", C_BAR_TEXT);
    for (int i = 0; i < 7; i++) canvas_letters(c, x + i * DAY_W + 8, y + 38, &"Mo\0Tu\0We\0Th\0Fr\0Sa\0Su"[i * 3], C_BAR_DIM);
    for (int d = 1; d <= days_in(month, year); d++) {
        int at = first + d - 1, dx = x + at % 7 * DAY_W, dy = y + 62 + at / 7 * DAY_H;
        int now = d == today.day && month == today.month && year == today.year;
        if (now) canvas_fill(c, dx + 2, dy, DAY_W - 4, DAY_H - 2, C_TITLE);
        two_digits(n, d);
        canvas_letters(c, dx + (d < 10 ? 12 : 8), dy + 2, d < 10 ? n + 1 : n, now || at % 7 < 5 ? C_BAR_TEXT : C_BAR_DIM);
    }
}

void tray_language(void) {
    layout_switch();
    if (tip == LANGUAGE) { damage_tip(); write_tip(); damage_tip(); }
    aode_damage(sign_x(LANGUAGE), bar_y, LANG_W, TASKBAR_HEIGHT);
}

void tray_press(int x) {
    int now = -1, open = x >= sign_x(SIGNS) && !calendar;
    if (open || calendar) damage_calendar();
    if (open) { month = today.month; year = today.year; }
    calendar = open;
    for (int i = 0; i < SIGNS && x >= 0; i++) if (x >= sign_x(i) && x < sign_x(i + 1)) now = i;
    if (now == LANGUAGE) tray_language();
    else if (now == tip) now = -1;
    damage_tip();
    tip = now;
    if (tip < 0) return;
    write_tip();
    damage_tip();
}

void tray_draw(canvas_t* c) {
    int y = bar_y + (TASKBAR_HEIGHT - 20) / 2;
    canvas_letters(c, sign_x(LANGUAGE) + 4, y + 1, layout_bulgarian() ? "\xC1\xC3\xD0" : "ENG", C_BAR_TEXT);
    icon_draw(c, sign_x(BATTERY) + 5, y, has_battery ? "battery" : "mains", 20);
    icon_draw(c, sign_x(NETWORK) + 5, y, online ? "net_on" : "net_off", 20);
    icon_draw(c, sign_x(SOUND) + 5, y, "sound_off", 20);
    canvas_letters(c, screen_w - 8 - 9 * (int)strlen(clock_text), bar_y + 2, clock_text, C_BAR_TEXT);
    canvas_letters(c, screen_w - 8 - 9 * (int)strlen(date_text), bar_y + 19, date_text, C_BAR_TEXT);
    if (calendar) draw_calendar(c);
    if (tip < 0) return;
    int x = screen_w - 4 - tip_w();
    canvas_tint(c, x, bar_y - 4 - TIP_H, tip_w(), TIP_H, C_BAR, 244);
    canvas_letters(c, x + 12, bar_y - 4 - TIP_H + 8, tip_text[0], C_BAR_TEXT);
    canvas_letters(c, x + 12, bar_y - 4 - TIP_H + 27, tip_text[1], C_BAR_DIM);
}

void tray_second(void) {
    rtc_time_t t;
    rtc_read(&t);
    char now[6] = "00:00", date[11] = "00.00.0000";
    two_digits(now, t.hour);
    two_digits(now + 3, t.minute);
    two_digits(date, t.day);
    two_digits(date + 3, t.month);
    two_digits(date + 6, t.year / 100 % 100);
    two_digits(date + 8, t.year % 100);
    /* an address that nobody gave (dhcp 0) is only a guess of net.c */
    const net_config_t* net = net_get_config();
    int is_online = net_get_status()->driver != NET_DRIVER_NONE && net->configured && net->dhcp;
    if (calendar && t.day != today.day) damage_calendar();
    today = t;
    if (strcmp(now, clock_text) == 0 && strcmp(date, date_text) == 0 && is_online == online) return;
    strcpy(clock_text, now);
    strcpy(date_text, date);
    online = is_online;
    if (tip == NETWORK) { damage_tip(); write_tip(); damage_tip(); }
    aode_damage(tray_x(), bar_y, screen_w - tray_x(), TASKBAR_HEIGHT);
}
