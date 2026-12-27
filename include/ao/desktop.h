#ifndef AO_DESKTOP_H
#define AO_DESKTOP_H

/* SYS_DESKTOP: what only the desktop may ask of the kernel. AODE (apps/desktop/aode/) is a program; the kernel
 * (kernel/window/) has what must outlive it: each window's pixels, the keys and events that wait for its program, and
 * the terminals. Where a window is, what is around it and who gets a key is the desktop's work alone.
 * As in calls.h, the integer types come from whoever includes it.
 *
 * For the desktop ao_screen, ao_blit, ao_getkey and ao_mouse_event mean the whole screen and all keys.
 * The call is refused (-1) for every other program. */

#define DESK_WINDOWS     1      /* a: desk_window_t[], b: room. How many, the oldest first; what changed is told once */
#define DESK_PIXELS      2      /* a: desk_pixels_t* */
#define DESK_CELLS       3      /* a: window, b: uint16_t*, all rows of a terminal: glyph | color << 8, as VGA has them */
#define DESK_KEY         4      /* a: window, b: key */
#define DESK_MOUSE       5      /* a: window, b: mouse_event_t*, from its corner */
#define DESK_PLACE       6      /* a: desk_place_t* */
#define DESK_RESIZE      7      /* a: window, b: width | height << 32 */
#define DESK_CLOSE       8      /* a: window, b: 0 asks its program to end, 1 ends it. 1: a terminal that waits for its command */
#define DESK_SELECT      9      /* a: window, b: column | row << 32: from here */
#define DESK_SELECT_TO   10     /* the same: to here */
#define DESK_SELECT_NONE 11     /* a: window */
#define DESK_COPY        12     /* a: window: what is selected goes to the clipboard. 1, 0: nothing is, -1: no memory */
#define DESK_TERMINAL    13     /* a: title. A new terminal with a shell: its window, or -1 */
#define DESK_STATE       14     /* a: desk_state_t*, b: 1 reads the settings again */
#define DESK_LANGUAGE    15     /* a: 1 Bulgarian letters */
#define DESK_STAY        16     /* it was asked to end, but a program is still open */

#define DESK_WINDOWS_MAX 16
#define WINDOW_TITLE     64     /* bytes of a title that are kept, with the 0 */

/* desk_window_t.terminal */
#define DESK_IS_TERMINAL 1
#define DESK_PROGRAM     2      /* a program is in front, and gets the mouse */
#define DESK_PROMPT      4      /* the shell waits, and nothing is typed yet */
#define DESK_RUNNING     8      /* a command, a program or the editor */
#define DESK_KEYS        16     /* it has not taken all keys yet */

typedef struct {
    int32_t id;                 /* counts up */
    int32_t program;            /* its program's or shell's pid; 0: the first terminal, which cannot be closed */
    int32_t w, h;               /* the inside: pixels, or a terminal's columns and rows */
    int32_t resizable;
    int32_t terminal;           /* DESK_IS_TERMINAL and so on; 0: a program draws in it */
    uint32_t took;              /* how many keys and buttons its program has taken: it still works for its user */
    int32_t x0, y0, x1, y1;     /* what changed since the last time, in the same units as w and h; x0 >= x1: nothing */
    char title[WINDOW_TITLE];
    char icon[32];              /* its program's name: the title may become a page's or a file's */
} desk_window_t;

/* Copies w*h pixels of a window from (x, y) on to `to`, whose rows are `stride` pixels apart. */
typedef struct {
    int32_t id, x, y, w, h, stride;
    uint32_t* to;
} desk_pixels_t;

/* Where the inside of a window is on the screen, and whether it is the one in front (ao_mouse, ao_end_process). */
typedef struct { int32_t id, x, y, front; } desk_place_t;

typedef struct {
    int32_t quit;               /* 1: the desktop is to end; 2: and then the computer restarts or turns off */
    int32_t bulgarian;          /* the keyboard's letters */
    int32_t dark;               /* the settings, /etc/aode.cfg */
    uint32_t color;
    int32_t battery;            /* there is one */
    int32_t card, online;       /* a network card; and an address that somebody gave */
    uint32_t ip;
    int32_t busy;               /* with b: a file operation is going on, and reading would wait for it */
} desk_state_t;

/* How the desktop ends: ao_exit() with one of these. Anything else was an accident, and it is started again. */
#define DESK_LEFT        0      /* back to the shell */
#define DESK_RESTART     1      /* the computer */
#define DESK_TURN_OFF    2

#endif
