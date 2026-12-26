#ifndef AODE_BAR_H
#define AODE_BAR_H

/* Between the files of the bar: taskbar.c (the bar itself), menu.c (its
 * menu, which is also the search; found.c finds), tray.c (the signs and the clock at the right) and calendar.c */

#include "../aode_internal.h"
#include "rtc.h"

#define C_BAR       0x1A1D28    /* lets some of what is under it through */
#define C_BAR_LIT   0x3A4056    /* what is chosen, and the search field */
#define C_BAR_TEXT  0xE6E9F0
#define C_BAR_DIM   0x9AA1B5
#define C_BAR_LINE  0x6CA8FF    /* under the button of the window in front */
#define BAR_CLEAR   228         /* of 255: how much of the bar's own color */

#define START_W     48
#define SEARCH_X    52
#define SEARCH_W    190

void menu_init(int bar_y);
void menu_close(void);
void menu_press_start(void);
const char* menu_query(void);           /* what was typed in the search */
void menu_draw(canvas_t* c);
int  menu_mouse(const mouse_event_t* e);        /* gets every event; 1 if it was for the open menu */

void tray_init(int screen_w, int bar_y);
int  tray_x(void);                      /* it takes the bar from here to its right end */
void tray_draw(canvas_t* c);
int  tray_volume(int x, int y);         /* a button went down there: 1 if it set the volume */
void tray_tick(void);                   /* many times a second: the keyboard's language and the volume */
void tray_second(void);                 /* once a second: damages what changed */
void two_digits(char* out, int n);

void calendar_init(int screen_w, int bar_y);
int  calendar_is_open(void);
void calendar_show(int on);
void calendar_today(const rtc_time_t* t);       /* once a second */
int  calendar_press(int x, int y);      /* a button went down there: 1 if the calendar took it */
void calendar_draw(canvas_t* c);
extern const char* const month_names[12];
int  date_weekday(int day, int month, int year);        /* 0: Monday */

#endif
