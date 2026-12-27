#ifndef AODE_H
#define AODE_H

#include <stdint.h>
#include "mouse.h"

/* AODE, the optional desktop, is a program (apps/desktop/aode/). This is the kernel's part, kernel/window/: starting it,
 * and the windows it shows. */
int  boot_menu(void);       /* what to start: MENU_* (ao/bootmenu.h) */
int  aode_start(void);      /* 0, or -1 without a graphics mode or the program */
void aode_quit(void);               /* asks it to end */
void aode_quit_then(void (*then)(void));    /* asks it, and does this at the end, unless a program stays open */
int  aode_quit_wait(void);          /* asks and waits: 1 when it has ended, 0 if a program stays open */
int  aode_active(void);
int  aode_dark(void);               /* the settings ask for dark windows */
int  aode_boot_wanted(void);        /* /etc/aode.cfg says to start it at boot */
int  aode_set_boot(int on);         /* 0, or -1 if the file could not be written */
void aode_abandon(void);    /* a panic: gives the screen back to the terminal, interrupts off */
void aode_process_gone(uint64_t pid);   /* a process ended; interrupts off */

/* The calling program's window, for its system calls while the desktop runs. The
 * pointers are already checked. Drawing opens a window if it has none. */
int  aode_is_desktop(void);         /* the caller is the desktop itself: it has the whole screen, all keys and the mouse */
int  aode_draws(void);              /* the caller draws in a window, not on the screen */
int  aode_has_window(void);
int  aode_has_keys(void);           /* its window is the one in front */
int  aode_window(const char* title, int w, int h);
int  aode_window_title(const char* title);
int  aode_window_size(int* w, int* h);
int  aode_screen(int* w, int* h);
int  aode_fill(int x, int y, int w, int h, uint32_t rgb);
int  aode_blit(int x, int y, int w, int h, const uint32_t* pixels);
int  aode_text(int x, int y, const char* s, int len, uint32_t fg, uint32_t bg);
int  aode_getkey(void);
int  aode_mouse_event(mouse_event_t* out);
void aode_mouse(int* x, int* y, int* buttons);   /* from the screen to the window */

#endif
