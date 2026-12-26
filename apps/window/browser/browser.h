#ifndef BROWSER_H
#define BROWSER_H

/* browser.aob, in parts:
 *   main.c      the window's events and keys
 *   view.c      the page in lines, and what is drawn
 *   navigate.c  from one page to another: addresses, links, forms, the way back
 *   page/       turns HTML into text with links and forms
 *   net/        addresses, cookies, and getting pages from a server */

#include "aoui.h"
#include "page/page.h"
#include "net/net.h"

#define TOP 36                          /* the buttons and the address */
#define BOTTOM 20                       /* what goes on */

/* view.c */
extern page_t page;
extern int top, nlines;                 /* the first line that is seen, and how many there are */
extern int chosen;                      /* the link for Enter, 0: none */
extern int cursor;                      /* the byte in the chosen text field */
extern char field[URL_MAX];             /* the address as it is typed */
extern int field_at;                    /* the cursor in it; -1: the keys are for the page */
extern char status[URL_MAX];
extern ui_button_t buttons[3];
control_t* control_of(int link);        /* 0: it is a real link */
int is_text(const control_t* c);
int rows(void);
void layout(int keep_place);            /* breaks the text into lines, and shows the first or the same ones */
int line_of(int place);
void scroll_to(int line);
void take(int link);                    /* makes a link or a control the one that keys are for */
void choose(int step);                  /* the next one, or the one before */
int link_at(int x, int y);
void draw(void);
void draw_status(void);

/* navigate.c */
#define HOME "about:home"
extern char url[URL_MAX];               /* of the page that is shown */
void show_message(const char* title, const char* text);
void go(void);                          /* to what is typed as an address */
const char* base(void);                 /* what addresses in the page start from */
void home(void);
void back(void);
void reload(void);
void activate(int link);                /* Enter or a click */
void send_form(int form, const control_t* pressed);

#endif
