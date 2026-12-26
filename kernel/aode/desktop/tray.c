/* The right end of the bar: language, battery, network, sound, and the clock with the date and a calendar.
 * It shows only what the system knows; a click on a sign says it in words. */
#include "bar.h"
#include "battery.h"
#include "keyboard.h"
#include "net.h"
#include "rtc.h"
#include "sound.h"
#include "string.h"

#define SIGN_W  30
#define LANG_W  36
#define CLOCK_W 100
#define TIP_H   52

enum { LANGUAGE, BATTERY, NETWORK, SOUND, SIGNS, NEWS };

static int screen_w, bar_y, has_battery, online;
static int bulgarian, loud;             /* what the bar shows; loud: 0 to 100, -1: no sound */
static int tip;                         /* the sign that is told about, NEWS, or -1 */
static char tip_text[2][40];
static char clock_text[6], date_text[11];

int tray_x(void) { return screen_w - CLOCK_W - LANG_W - 3 * SIGN_W; }

void tray_init(int width, int y) {
    screen_w = width;
    bar_y = y;
    tip = -1;
    calendar_init(width, y);
    bulgarian = keyboard_bulgarian();
    has_battery = battery_present();
    loud = sound_ready() ? sound_volume() : -1;
    online = 0;
    clock_text[0] = date_text[0] = '\0';
}

static int sign_x(int sign) { return tray_x() + (sign ? LANG_W + (sign - 1) * SIGN_W : 0); }

static int tip_w(void) {
    size_t a = strlen(tip_text[0]), b = strlen(tip_text[1]);
    return (int)(a > b ? a : b) * 9 + 24;
}

static void damage_tip(void) { if (tip >= 0) aode_damage(screen_w - 4 - tip_w(), bar_y - 4 - TIP_H, tip_w(), TIP_H); }

void two_digits(char* out, int n) { out[0] = (char)('0' + n / 10); out[1] = (char)('0' + n % 10); }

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
    if (tip == LANGUAGE) tell(bulgarian ? "Keyboard: Bulgarian (phonetic)" : "Keyboard: English (US)", "Alt+Shift or a click changes it.");
    else if (tip == BATTERY && has_battery) tell("This computer has a battery.", "Its charge cannot be read yet.");
    else if (tip == BATTERY) tell("No battery found", "Runs on mains power.");
    else if (tip == SOUND && loud >= 0) {
        tell("Volume:   0%", "                        ");       /* room for the line that a click changes */
        for (int n = loud, at = 10; n; n /= 10) tip_text[0][at--] = (char)('0' + n % 10);
    } else if (tip == SOUND) tell("No sound", "No HD Audio in this computer.");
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

void taskbar_say(const char* text) { tray_tell(text, ""); }

int tray_volume(int x, int y) {
    int left = screen_w - 4 - tip_w();
    if (tip != SOUND || loud < 0 || x < left || x >= screen_w - 4 || y < bar_y - 4 - TIP_H || y >= bar_y - 4) return 0;
    sound_set_volume((x - left - 12) * 100 / (tip_w() - 24));
    return 1;
}

void tray_tick(void) {
    int now = sound_ready() ? sound_volume() : -1;
    if (now != loud) {
        loud = now;
        if (tip == SOUND) { damage_tip(); write_tip(); damage_tip(); }
        aode_damage(sign_x(SOUND), bar_y, SIGN_W, TASKBAR_HEIGHT);
    }
    if (bulgarian == keyboard_bulgarian()) return;
    bulgarian = !bulgarian;
    if (tip == LANGUAGE) { damage_tip(); write_tip(); damage_tip(); }
    aode_damage(sign_x(LANGUAGE), bar_y, LANG_W, TASKBAR_HEIGHT);
}

void tray_press(int x) {
    int now = -1, open = x >= sign_x(SIGNS) && !calendar_is_open();
    calendar_show(open);
    for (int i = 0; i < SIGNS && x >= 0; i++) if (x >= sign_x(i) && x < sign_x(i + 1)) now = i;
    if (now == LANGUAGE) { keyboard_set_bulgarian(!bulgarian); tray_tick(); }
    else if (now == tip) now = -1;
    damage_tip();
    tip = now;
    if (tip < 0) return;
    write_tip();
    damage_tip();
}

void tray_draw(canvas_t* c) {
    int y = bar_y + (TASKBAR_HEIGHT - 20) / 2;
    canvas_letters(c, sign_x(LANGUAGE) + 4, y + 1, bulgarian ? "\xC1\xC3\xD0" : "ENG", C_BAR_TEXT);
    icon_draw(c, sign_x(BATTERY) + 5, y, has_battery ? "battery" : "mains", 20);
    icon_draw(c, sign_x(NETWORK) + 5, y, online ? "net_on" : "net_off", 20);
    if (loud <= 0) icon_draw(c, sign_x(SOUND) + 5, y, "sound_off", 20);
    for (int i = 0; i < 4 && loud > 0; i++) canvas_fill(c, sign_x(SOUND) + 6 + i * 5, y + 13 - i * 4, 3, 5 + i * 4, loud > i * 25 ? C_BAR_TEXT : C_BAR_LIT);
    canvas_letters(c, screen_w - 8 - 9 * (int)strlen(clock_text), bar_y + 2, clock_text, C_BAR_TEXT);
    canvas_letters(c, screen_w - 8 - 9 * (int)strlen(date_text), bar_y + 19, date_text, C_BAR_TEXT);
    calendar_draw(c);
    if (tip < 0) return;
    int x = screen_w - 4 - tip_w();
    canvas_tint(c, x, bar_y - 4 - TIP_H, tip_w(), TIP_H, C_BAR, 244);
    canvas_letters(c, x + 12, bar_y - 4 - TIP_H + 8, tip_text[0], C_BAR_TEXT);
    canvas_letters(c, x + 12, bar_y - 4 - TIP_H + 27, tip_text[1], C_BAR_DIM);
    if (tip != SOUND || loud < 0) return;
    canvas_fill(c, x + 12, bar_y - 4 - TIP_H + 33, tip_w() - 24, 6, C_BAR_LIT);
    canvas_fill(c, x + 12, bar_y - 4 - TIP_H + 33, (tip_w() - 24) * loud / 100, 6, C_BAR_LINE);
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
    /* an address that nobody gave is no connection */
    const net_config_t* net = net_get_config();
    int is_online = net_get_status()->driver != NET_DRIVER_NONE && net->configured && !net->guessed;
    calendar_today(&t);
    if (strcmp(now, clock_text) == 0 && strcmp(date, date_text) == 0 && is_online == online) return;
    strcpy(clock_text, now);
    strcpy(date_text, date);
    online = is_online;
    if (tip == NETWORK) { damage_tip(); write_tip(); damage_tip(); }
    aode_damage(tray_x(), bar_y, screen_w - tray_x(), TASKBAR_HEIGHT);
}
