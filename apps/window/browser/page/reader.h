#ifndef READER_H
#define READER_H

/* What the files that read a page share. Only they include this.
 *   html.c        elements, and the way through the page
 *   tags.c        a tag's name and attributes
 *   characters.c  the page's encoding, entities, and how a character is written on this screen
 *   fields.c      what a form consists of
 *   output.c      puts text, links and strings into page_t; nothing is written outside it */

#include "page.h"

typedef struct { const char* at; int n; } slice_t;
/* What is of use among the attributes of a tag; at is 0 for those it does not have. */
typedef struct { slice_t href, alt, name, type, value, action, method, enctype, hint; int on, disabled, found; } tag_t;

typedef struct {
    page_t* page;
    const char* raw;
    int raw_size;
    const char* wanted;
    uint16_t link;                      /* the link the text belongs to now */
    int bold, heading, pre, depth;      /* how many of these are open */
    int space, breaks;                  /* what comes in front of the next character */
    int form, button;                   /* open now; button: its link */
    int target_next;                    /* the element that is looked for starts with the next character */
    unsigned unclosed;                  /* of the elements whose text is not shown: those with no end in the rest of the page */
    int items[8];                       /* the next number in each list, 0: a list without */
} reader_t;
extern reader_t reader;

/* characters.c */
static inline int is_space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }
int same(slice_t s, const char* word);                  /* word in small letters */
int decode(const char* s, int n, uint32_t* u);          /* one character at s, at most n bytes; returns its length */
const char* spelled(uint32_t u);                        /* in UTF-8, with the characters the screen has */
int is_1251(const char* s, int n);                      /* whether a page is in cp1251 rather than UTF-8 */
int address(slice_t v, int link, char* out, int max);   /* an address (link) or a value in UTF-8, with its entities written out: its length, or -1 */

/* tags.c */
int find_end(int at, slice_t name);                     /* the place after "</name ... >", or -1 */
tag_t attributes_of(int* at);                           /* the attributes from *at on, to the end of the tag */

/* output.c */
void emit(uint32_t u);                                      /* one that is seen, after the spaces and ends of lines that were due */
void say(const char* s);
void text(const char* s, int n);                        /* as it is in the page */
void block(int n);                                      /* at least n ends of lines before what comes next: 1 a new line, 2 an empty one between */
int keep(slice_t v, int link);                          /* puts it among the page's strings: where it is, or 0, which is the empty one */
int keep_shown(slice_t v, int room, int typed);         /* the same as it is seen, or typed (every character stays), in room bytes */
void new_link(int href);

/* fields.c */
void new_form(const tag_t* t);
void input_field(const tag_t* t);
void list_field(const tag_t* t, int at, int end);       /* its options are from at to end */
void text_field(int type, const tag_t* t, int room);
void start_button(const tag_t* t);
void end_button(void);

#endif
