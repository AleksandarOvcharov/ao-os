#ifndef AODE_SYS_H
#define AODE_SYS_H

/* What the desktop asks of the system. sys.c does it with system calls; the host tests have their own. */

#include <stdint.h>
#include "ao/desktop.h"
#include "mouse.h"              /* mouse_event_t */
#include "rtc.h"                /* rtc_time_t */

extern desk_state_t state;      /* what the kernel told last */
int  sys_state(int all);        /* asks again; all: also for the settings. 0, or -1: this is not the desktop */
void sys_language(int bulgarian);
int  sys_volume(int volume);    /* 0 to 100, -1: only asks; -1: there is no sound */

uint32_t sys_ticks(void);       /* hundredths of a second */
void sys_clock(rtc_time_t* t);

int  sys_key(void);             /* the next one, or 0 */
int  sys_mouse(mouse_event_t* e);

/* Files. An entry of a folder is as ao_readdir_n() gives it. */
typedef struct { char name[256]; uint32_t size, is_dir; } entry_t;
int  sys_folder(const char* folder, uint32_t from, const entry_t** list);      /* the next ones from this on: how many, 0 at the end */

/* The windows: desktop.h */
int  sys_windows(desk_window_t* out, int max);
int  sys_pixels(const desk_pixels_t* p);
int  sys_cells(int id, uint16_t* out);
int  sys_resize(int id, int w, int h);
void sys_place(int id, int x, int y, int front);
int  sys_close(int id, int force);
void sys_stay(void);
void sys_give_key(int id, int key);
void sys_give_mouse(int id, const mouse_event_t* e);

#endif
