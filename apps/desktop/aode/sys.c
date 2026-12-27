/* The system calls of the desktop */
#include "ao.h"
#include "sys.h"
#include "aode_internal.h"

desk_state_t state;

static long desk(int what, uint64_t a, uint64_t b) { return syscall(SYS_DESKTOP, (uint64_t)what, a, b); }

int  sys_state(int all) { return (int)desk(DESK_STATE, (uintptr_t)&state, (uint64_t)all); }
void sys_language(int bulgarian) { desk(DESK_LANGUAGE, (uint64_t)bulgarian, 0); state.bulgarian = bulgarian; }
int  sys_volume(int volume) { return ao_volume(volume); }

uint32_t sys_ticks(void) { return (uint32_t)ao_uptime(); }

void sys_clock(rtc_time_t* t) {
    _Static_assert(sizeof *t == sizeof(ao_time_t), "the same time");
    ao_time((ao_time_t*)t);
}

int sys_key(void) { return ao_getkey(); }

int sys_mouse(mouse_event_t* e) {
    _Static_assert(sizeof *e == sizeof(ao_mouse_event_t), "the same event");
    return ao_mouse_event((ao_mouse_event_t*)e) > 0;
}

/* The programs that the desktop starts have its folder, so it goes back there. */
int sys_folder(const char* folder, uint32_t from, const entry_t** list) {
    static entry_t some[64];
    _Static_assert(sizeof some[0] == sizeof(ao_dirent_t), "the same entry");
    char home[256];
    *list = some;
    if (ao_getcwd(home, sizeof home) < 0 || ao_chdir(folder) != 0) return 0;
    int n = ao_readdir_n(from, (ao_dirent_t*)some, 64);
    ao_chdir(home);
    return n < 0 ? 0 : n;
}

int  sys_windows(desk_window_t* out, int max) { return (int)desk(DESK_WINDOWS, (uintptr_t)out, (uint64_t)max); }
int  sys_pixels(const desk_pixels_t* p) { return (int)desk(DESK_PIXELS, (uintptr_t)p, 0); }
int  sys_cells(int id, uint16_t* out) { return (int)desk(DESK_CELLS, (uint64_t)id, (uintptr_t)out); }
int  sys_resize(int id, int w, int h) { return (int)desk(DESK_RESIZE, (uint64_t)id, ao_xy(w, h)); }
int  sys_close(int id, int force) { return (int)desk(DESK_CLOSE, (uint64_t)id, (uint64_t)force); }
void sys_stay(void) { desk(DESK_STAY, 0, 0); state.quit = 0; }
void sys_give_key(int id, int key) { desk(DESK_KEY, (uint64_t)id, (uint64_t)key); }
void sys_give_mouse(int id, const mouse_event_t* e) { desk(DESK_MOUSE, (uint64_t)id, (uintptr_t)e); }

void sys_place(int id, int x, int y, int front) {
    desk_place_t p = { id, x, y, front };
    desk(DESK_PLACE, (uintptr_t)&p, 0);
}
