#ifndef BROWSER_H
#define BROWSER_H

/* browser.aob, in parts:
 *   ../browser.c  the window
 *   url.c         addresses
 *   html.c        turns a page into text with links
 *   forms.c       fields and buttons, and what is sent for them
 *   fetch.c       gets it from the server
 * What comes from the network is read here, without the kernel's rights. */

#include "ao.h"

#define URL_MAX   1024
#define RAW_MAX   (1024 * 1024)
#define TEXT_MAX  (512 * 1024)
#define LINK_MAX  4095
#define HREF_MAX  (256 * 1024)
#define FORM_MAX  64
#define CONTROL_MAX 1024
#define DATA_MAX  (32 * 1024)           /* what a form may send */

/* What is known about a character, besides which link it belongs to (1 on; 0: none). */
#define A_LINK    0x0FFF
#define A_HEADING 0x1000
#define A_BOLD    0x2000
#define A_INDENT  14                    /* 0 to 3, from this bit on */

/* A field or button of a form. Addresses in the page's strings (hrefs) are 0 if there is no such thing. */
enum { C_TEXT, C_PASSWORD, C_HIDDEN, C_CHECK, C_RADIO, C_SUBMIT, C_SELECT };
typedef struct {
    uint8_t type, on, edited;           /* on: ticked */
    int form;
    int link;                           /* its place among the links, 0: not seen */
    int width;                          /* characters on the screen */
    int name, value;                    /* as the server wrote them, in UTF-8 */
    int typed, room;                    /* text fields: what is in it, in the screen's characters */
    int hint;
    int options, count, at;             /* a list: value, text, value, text...; at: the chosen one */
} control_t;
typedef struct { int action, post, files; } form_t;     /* files: wants a way of sending that there is not */

typedef struct {
    char text[TEXT_MAX];                /* '\n' only where a line has to end */
    uint16_t attr[TEXT_MAX];
    int size;
    char hrefs[HREF_MAX];               /* as they are in the page, one after the other */
    int nhrefs;
    control_t controls[CONTROL_MAX];
    form_t forms[FORM_MAX + 1];
    int ncontrols, nforms;
    int link_href[LINK_MAX + 1], link_at[LINK_MAX + 1];     /* where its address and its first character are; -1 - n: control n instead of an address */
    int nlinks;
    char title[32], base[URL_MAX];      /* base: what addresses in the page start from, if it says so */
    int target;                         /* where the element that was looked for is, or -1 */
} page_t;

/* n bytes of a page. target: an element's id, or "". */
void html_read(page_t* p, const char* raw, int n, const char* target);
void text_read(page_t* p, const char* raw, int n);      /* a text file */

/* forms.c. control_show writes what the control looks like into the page's text; cursor: the place in a text field that has to be seen. */
void control_show(page_t* p, control_t* c, int cursor);
const char* control_option(const page_t* p, const control_t* c, int i, int text);
int control_press(page_t* p, control_t* c, int key);     /* ticks it or chooses the next one (key: that starts with this letter). 0: it does not do that */
/* The form's names and values with '&' between them, sent with this button (0: Enter). The length, or -1: too much. */
int form_data(const page_t* p, int form, const control_t* button, char* out, int max);

/* What ref means in the page at base, without the part after '#'. out has room for URL_MAX. 0, or -1: not a web address, or too long. */
int url_join(const char* base, const char* ref, char* out);

/* Gets url, which becomes the address it was found at. *data: what to send to it, or 0; becomes 0 if a redirect led to a page that does not want it. Returns the bytes in raw, or -1: *why says what is wrong. */
typedef struct { char type[32]; int status, whole; } reply_t;
int fetch(char* url, const char** data, char* raw, reply_t* reply, int (*progress)(int bytes), const char** why);    /* progress: not 0 to stop */

#endif
