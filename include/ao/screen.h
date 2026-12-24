#ifndef AO_SCREEN_H
#define AO_SCREEN_H

/* Pictures, windows, the mouse and the clipboard */

#include "ao/base.h"

/* SYS_MOUSE_EVENT fills this in */
typedef struct {
    int32_t type;               /* AO_MOUSE_MOVED, AO_MOUSE_PRESSED or AO_MOUSE_RELEASED */
    int32_t x, y;               /* pixels */
    int32_t col, row;           /* the text cell under the pointer */
    int32_t buttons;            /* held after this event */
    int32_t button;             /* pressed/released: which one */
} ao_mouse_event_t;

#define AO_MOUSE_MOVED    1
#define AO_MOUSE_PRESSED  2
#define AO_MOUSE_RELEASED 3
#define AO_MOUSE_WHEEL    4     /* button: 1 down, -1 up */

// Graphics: pixels on the screen, colors 0x00RRGGBB (AO_RGB(r, g, b)).
// The terminal is redrawn when the program ends.
#define AO_RGB(r, g, b) ((uint32_t)(((r) & 0xFF) << 16 | ((g) & 0xFF) << 8 | ((b) & 0xFF)))

/* The screen size in pixels. -1 in text mode, where there is nothing to draw on. */
static inline int ao_screen(ao_screen_t* out) {
    return syscall(SYS_GFX_INFO, (uintptr_t)out, 0, 0);
}

static inline uint64_t ao_xy(int a, int b) {
    return (uint64_t)(uint32_t)a | (uint64_t)(uint32_t)b << 32;
}

static inline int ao_fill_rect(int x, int y, int w, int h, uint32_t rgb) {
    return syscall(SYS_GFX_FILL, ao_xy(x, y), ao_xy(w, h), rgb);
}

static inline int ao_draw_pixel(int x, int y, uint32_t rgb) {
    return ao_fill_rect(x, y, 1, 1, rgb);
}

/* Text in the 8x16 font; each character is 8 pixels wide. */
static inline int ao_draw_text(int x, int y, const char* s, uint32_t fg, uint32_t bg) {
    return syscall(SYS_GFX_TEXT, ao_xy(x, y), (uintptr_t)s, ao_xy((int)fg, (int)bg));
}

/* w*h pixels, row after row. */
static inline int ao_blit(int x, int y, int w, int h, const uint32_t* pixels) {
    return syscall(SYS_GFX_BLIT, ao_xy(x, y), ao_xy(w, h), (uintptr_t)pixels);
}

/* The next thing the mouse did (moves are folded together). 1 and the event, or 0 if
 * nothing happened since the last call. Only the program that has the keyboard gets them. */
static inline int ao_mouse_event(ao_mouse_event_t* out) {
    return syscall(SYS_MOUSE_EVENT, (uintptr_t)out, 0, 0);
}



/* A window of w*h pixels on the desktop (AODE); one per program. After this ao_screen,
 * the drawing calls, keys and mouse events are about the window: (0, 0) is its corner.
 * -1 without the desktop: then the same calls have the whole screen. Closing the
 * window sends SIGTERM, which ends the program unless it catches it. */
static inline int ao_window(const char* title, int w, int h) {
    return syscall(SYS_WINDOW, (uintptr_t)title, (uint64_t)w, (uint64_t)h);
}

/* Another title for the window, cut to 31 characters. -1 without a window. */
static inline int ao_window_title(const char* title) {
    return syscall(SYS_WINDOW_TITLE, (uintptr_t)title, 0, 0);
}

/* The window's size now: the user may change it, and then all must be drawn again. -1 without a window. */
static inline int ao_window_size(int* w, int* h) {
    int v = syscall(SYS_WINDOW_SIZE, 0, 0, 0);
    if (v < 0) return -1;
    *w = v >> 16;
    *h = v & 0xFFFF;
    return 0;
}

static inline int ao_mouse(ao_mouse_t* out) {
    return syscall(SYS_MOUSE, (uintptr_t)out, 0, 0);
}

/* 1 if the settings ask for dark windows. */
static inline int ao_dark(void) { return syscall(SYS_DARK, 0, 0, 0); }

/* The clipboard, shared by all programs and the desktop's terminal: up to 256 KB of text without '\0'.
 * ao_clip_set gives 0, or -1: then it is as it was. ao_clip_get copies at most max bytes, without a
 * '\0' at the end, and returns the size of all; ao_clip_get(0, 0) only asks. */
static inline int ao_clip_set(const char* text, uint32_t len) {
    return syscall(SYS_CLIP_SET, (uintptr_t)text, len, 0);
}

static inline int ao_clip_get(char* out, uint32_t max) {
    return syscall(SYS_CLIP_GET, (uintptr_t)out, max, 0);
}

#endif
