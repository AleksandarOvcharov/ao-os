/* The month over the clock, and what else is known about days */
#include "bar.h"
#include "string.h"

static int screen_w, bar_y;
static rtc_time_t today;
static int is_shown, month, year;       /* what it shows: 1..12 */

#define DAY_W 34
#define DAY_H 24
#define CAL_W (7 * DAY_W + 20)
#define CAL_H (6 * DAY_H + 72)

static int left(void) { return screen_w - 4 - CAL_W; }
static int top(void) { return bar_y - 4 - CAL_H; }

static void damage(void) { aode_damage(left(), top(), CAL_W, CAL_H); }

const char* const month_names[12] = { "January", "February", "March", "April", "May", "June",
    "July", "August", "September", "October", "November", "December" };

static int leap(int y) { return y % 4 == 0 && (y % 100 != 0 || y % 400 == 0); }

static int days_in(int m, int y) { return m == 2 ? 28 + leap(y) : 30 + ((m + m / 8) & 1); }

int date_weekday(int d, int m, int y) {
    if (m < 3) { m += 12; y--; }
    return (d + (13 * (m + 1)) / 5 + y + y / 4 - y / 100 + y / 400 + 5) % 7;
}

int calendar_press(int x, int y) {
    if (!is_shown || x < left() || x >= left() + CAL_W || y < top() || y >= top() + CAL_H) return 0;
    if (y >= top() + 34) return 1;
    int by = x < left() + 40 ? -1 : x >= left() + CAL_W - 40 ? 1 : 0;
    if (!by) { month = today.month; year = today.year; }        /* the name of the month: back to today */
    else if (by < 0 ? year > 1900 || month > 1 : year < 2200) {
        month += by;
        if (month == 0) { month = 12; year--; }
        if (month == 13) { month = 1; year++; }
    }
    damage();
    return 1;
}

void calendar_draw(canvas_t* c) {
    if (!is_shown) return;
    int x = left() + 10, y = top(), first = date_weekday(1, month, year);
    char title[20], n[3] = "";
    canvas_tint(c, left(), y, CAL_W, CAL_H, C_BAR, 250);
    strcpy(title, month_names[month - 1]);
    size_t len = strlen(title);
    title[len] = ' ';
    two_digits(title + len + 1, year / 100);
    two_digits(title + len + 3, year % 100);
    title[len + 5] = '\0';
    canvas_letters(c, left() + (CAL_W - 9 * (int)strlen(title)) / 2, y + 10, title, C_BAR_TEXT);
    canvas_letters(c, x + 10, y + 10, "<", C_BAR_TEXT);
    canvas_letters(c, left() + CAL_W - 30, y + 10, ">", C_BAR_TEXT);
    for (int i = 0; i < 7; i++) canvas_letters(c, x + i * DAY_W + 8, y + 38, &"Mo\0Tu\0We\0Th\0Fr\0Sa\0Su"[i * 3], C_BAR_DIM);
    for (int d = 1; d <= days_in(month, year); d++) {
        int at = first + d - 1, dx = x + at % 7 * DAY_W, dy = y + 62 + at / 7 * DAY_H;
        int now = d == today.day && month == today.month && year == today.year;
        if (now) canvas_fill(c, dx + 2, dy, DAY_W - 4, DAY_H - 2, C_TITLE);
        two_digits(n, d);
        canvas_letters(c, dx + (d < 10 ? 12 : 8), dy + 2, d < 10 ? n + 1 : n, now || at % 7 < 5 ? C_BAR_TEXT : C_BAR_DIM);
    }
}

void calendar_init(int width, int y) { screen_w = width; bar_y = y; is_shown = 0; }
int  calendar_is_open(void) { return is_shown; }

void calendar_show(int on) {
    if (on || is_shown) damage();
    if (on) { month = today.month; year = today.year; }
    is_shown = on;
}

void calendar_today(const rtc_time_t* t) {
    if (is_shown && t->day != today.day) damage();
    today = *t;
}
