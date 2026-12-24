/* Only the time and the date on the wallpaper, until a key or a button is pressed */
#include "../wm/wm.h"
#include "bar.h"
#include "rtc.h"
#include "string.h"
#include "../draw/termfont.h"

static int is_on, screen_h;
static char time_text[6], date_text[40];

int rest_is_on(void) { return is_on; }

static int left(void) { return screen_h / 12; }
static int top(void) { return screen_h * 6 / 10; }

static void read_clock(void) {
    static const char* const days[] = { "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday" };
    rtc_time_t t;
    char number[3] = "";
    rtc_read(&t);
    if (t.month < 1 || t.month > 12) t.month = 1;
    time_text[0] = (char)('0' + t.hour / 10);
    time_text[1] = (char)('0' + t.hour % 10);
    time_text[2] = ':';
    time_text[3] = (char)('0' + t.minute / 10);
    time_text[4] = (char)('0' + t.minute % 10);
    strcpy(date_text, days[date_weekday(t.day, t.month, t.year)]);
    strcat(date_text, ", ");
    if (t.day > 9) number[0] = (char)('0' + t.day / 10);
    number[strlen(number)] = (char)('0' + t.day % 10);
    strcat(date_text, number);
    strcat(date_text, " ");
    strcat(date_text, month_names[t.month - 1]);
}

void rest_start(int w, int h) {
    screen_h = h;
    is_on = 1;
    read_clock();
    aode_damage(0, 0, w, h);
}

void rest_end(void) {
    if (is_on) aode_damage(0, 0, 1920, screen_h);
    is_on = 0;
}

void rest_tick(void) {
    char before[6];
    if (!is_on) return;
    memcpy(before, time_text, sizeof before);
    read_clock();
    if (memcmp(before, time_text, sizeof before) != 0) aode_damage(left(), top(), 30 * DATE_W, CLOCK_H + DATE_H + 10);
}

void rest_draw(canvas_t* c) {
    wallpaper_draw(c);
    canvas_clock(c, left(), top(), time_text, C_BAR_TEXT);
    canvas_date(c, left() + 8, top() + CLOCK_H + 6, date_text, C_BAR_TEXT);
}
