#ifndef BROWSER_H
#define BROWSER_H

/* browser.aob, in parts:
 *   ../browser.c  the window
 *   url.c         addresses
 *   html.c        turns a page into text with links
 *   fetch.c       gets it from the server
 * What comes from the network is read here, without the kernel's rights. */

#include "ao.h"

#define URL_MAX   1024
#define RAW_MAX   (1024 * 1024)
#define TEXT_MAX  (512 * 1024)
#define LINK_MAX  4095
#define HREF_MAX  (192 * 1024)

/* What is known about a character, besides which link it belongs to (1 on; 0: none). */
#define A_LINK    0x0FFF
#define A_HEADING 0x1000
#define A_BOLD    0x2000
#define A_INDENT  14                    /* 0 to 3, from this bit on */

typedef struct {
    char text[TEXT_MAX];                /* '\n' only where a line has to end */
    uint16_t attr[TEXT_MAX];
    int size;
    char hrefs[HREF_MAX];               /* as they are in the page, one after the other */
    int nhrefs;
    int link_href[LINK_MAX + 1], link_at[LINK_MAX + 1];     /* where its address and its first character are */
    int nlinks;
    char title[32], base[URL_MAX];      /* base: what addresses in the page start from, if it says so */
    int target;                         /* where the element that was looked for is, or -1 */
} page_t;

/* n bytes of a page. target: an element's id, or "". */
void html_read(page_t* p, const char* raw, int n, const char* target);
void text_read(page_t* p, const char* raw, int n);      /* a text file */

/* What ref means in the page at base, without the part after '#'. out has room for URL_MAX. 0, or -1: not a web address, or too long. */
int url_join(const char* base, const char* ref, char* out);

/* Gets url, which becomes the address it was found at. Returns the bytes in raw, or -1: *why says what is wrong. */
typedef struct { char type[32]; int status, whole; } reply_t;
int fetch(char* url, char* raw, reply_t* reply, int (*progress)(int bytes), const char** why);    /* progress: not 0 to stop */

#endif
