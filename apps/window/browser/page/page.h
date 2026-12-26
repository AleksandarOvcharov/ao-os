#ifndef PAGE_H
#define PAGE_H

/* A page as text with links and forms. What comes from the network is read here, without the kernel's rights. */

#include "ao.h"
#include "../net/net.h"

#define TEXT_MAX  (512 * 1024)
#define LINK_MAX  4095
#define HREF_MAX  (512 * 1024)
#define FORM_MAX  64
#define CONTROL_MAX 1024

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
    int typed, room;                    /* text fields: what is in it, in UTF-8, and its bytes */
    int hint;
    int options, count, at;             /* a list: value, text, value, text...; at: the chosen one */
} control_t;
typedef struct { int action, post, files; } form_t;     /* files: wants a way of sending that there is not */

typedef struct {
    uint16_t text[TEXT_MAX];            /* characters, UTF8_BAD for those above 0xFFFF; '\n' only where a line has to end */
    uint16_t attr[TEXT_MAX];
    int size;
    char hrefs[HREF_MAX];               /* in UTF-8, one after the other */
    int nhrefs;
    control_t controls[CONTROL_MAX];
    form_t forms[FORM_MAX + 1];
    int ncontrols, nforms;
    int link_href[LINK_MAX + 1], link_at[LINK_MAX + 1];     /* where its address and its first character are; -1 - n: control n instead of an address */
    int nlinks;
    int cp1251;                         /* the page is not in UTF-8 but in that page of characters: forms go back like that */
    char title[96], base[URL_MAX];      /* base: what addresses in the page start from, if it says so */
    int target;                         /* where the element that was looked for is, or -1 */
} page_t;

/* n bytes of a page. target: an element's id, or "". */
void html_read(page_t* p, const char* raw, int n, const char* target);
void text_read(page_t* p, const char* raw, int n);      /* a text file */

/* controls.c. control_show writes what the control looks like into the page's text; cursor: the byte in a text field that has to be seen. */
void control_show(page_t* p, control_t* c, int cursor);
const char* control_option(const page_t* p, const control_t* c, int i, int text);
int control_press(page_t* p, control_t* c, int key);     /* ticks it or chooses the next one (key: that starts with this letter). 0: it does not do that */
/* The form's names and values with '&' between them, sent with this button (0: Enter). The length, or -1: too much. */
int form_data(const page_t* p, int form, const control_t* button, char* out, int max);

/* characters.c: a character as it is sent to a page in cp1251, with %, in at most 20 bytes. Its length. */
int sent_1251(uint32_t u, char* out);


/* search.c */
#define SEARCH_URL "https://frogfind.com/?q="
int are_words(const char* typed);                       /* rather than an address */
int search_address(const char* words, char* out);       /* out has room for URL_MAX. 0, or -1: too long */
/* Makes a page of our own of the service's: each result with a link to the place itself. Its size, or 0: it is not such a page. */
int search_page(const char* in, int size, char* out, int max);

#endif
