/* SYS_GETKEY, SYS_GFX_* and SYS_MOUSE: keys without waiting, drawing and the mouse */
#include "syscall_internal.h"
#include "gfx.h"
#include "mouse.h"
#include "keyboard.h"
#include "vga.h"
#include "aode.h"
#include "aode.h"

#define TEXT_MAX 256

static int lo(uint64_t v) { return (int)(int32_t)(uint32_t)v; }
static int hi(uint64_t v) { return (int)(int32_t)(uint32_t)(v >> 32); }

int sys_getkey(void) {
    if (aode_has_window()) return aode_getkey();
    if (aode_has_window()) return aode_getkey();
    process_t* self = process_get_current();
    if (!self || !process_is_foreground(self->pid)) return 0;
    return keyboard_getchar();
}

int sys_gfx_info(uint64_t out) {
    if (!gfx_width()) return -1;
    if (!user_out_ok(out, sizeof(ao_screen_t))) return -1;
    ao_screen_t* s = (ao_screen_t*)(uintptr_t)out;
    if (aode_active()) {
        int w, h;
        if (aode_screen(&w, &h) != 0) return -1;
        s->width = w;
        s->height = h;
        return 0;
    }
    s->width = gfx_width();
    s->height = gfx_height();
    return 0;
}

int sys_gfx_fill(uint64_t xy, uint64_t wh, uint32_t rgb) {
    if (!gfx_width()) return -1;
    if (aode_active()) return aode_fill(lo(xy), hi(xy), lo(wh), hi(wh), rgb & 0xFFFFFF);
    gfx_mark_dirty();
    gfx_fill_rect(lo(xy), hi(xy), lo(wh), hi(wh), rgb & 0xFFFFFF);
    return 0;
}

int sys_gfx_text(uint64_t xy, uint64_t text, uint64_t colors) {
    if (!gfx_width()) return -1;
    long len = user_str_len(text);
    if (len < 0) return -1;
    char s[TEXT_MAX];
    if (len >= TEXT_MAX) len = TEXT_MAX - 1;
    for (long i = 0; i < len; i++) s[i] = ((const char*)(uintptr_t)text)[i];
    s[len] = '\0';
    if (aode_active()) return aode_text(lo(xy), hi(xy), s, (int)len, (uint32_t)colors & 0xFFFFFF, (uint32_t)(colors >> 32) & 0xFFFFFF);
    gfx_mark_dirty();
    gfx_draw_string(lo(xy), hi(xy), s, (uint32_t)colors & 0xFFFFFF, (uint32_t)(colors >> 32) & 0xFFFFFF);
    return 0;
}

int sys_gfx_blit(uint64_t xy, uint64_t wh, uint64_t pixels) {
    int w = lo(wh), h = hi(wh);
    if (!gfx_width() || w <= 0 || h <= 0 || w > 4096 || h > 4096) return -1;
    if (!user_buf_ok(pixels, (uint64_t)w * h * 4)) return -1;
    if (aode_active()) return aode_blit(lo(xy), hi(xy), w, h, (const uint32_t*)(uintptr_t)pixels);
    gfx_mark_dirty();
    gfx_blit(lo(xy), hi(xy), w, h, (const uint32_t*)(uintptr_t)pixels);
    return 0;
}

int sys_put_cell(int row, int col, uint32_t cell) {
    process_t* self = process_get_current();
    if (!self || !process_is_foreground(self->pid)) return -1;
    gfx_mark_dirty();                        /* redraw the terminal when the program ends */
    terminal_put_cell(row, col, (char)cell, (uint8_t)(cell >> 8));
    return 0;
}

int sys_mouse_event(uint64_t out) {
    if (!user_out_ok(out, sizeof(mouse_event_t))) return -1;
    if (aode_active()) return aode_mouse_event((mouse_event_t*)(uintptr_t)out);
    process_t* self = process_get_current();
    if (!self || !process_is_foreground(self->pid)) return 0;
    return mouse_next_event((mouse_event_t*)(uintptr_t)out);
}

int sys_mouse(uint64_t out) {
    if (!user_out_ok(out, sizeof(ao_mouse_t))) return -1;
    ao_mouse_t* m = (ao_mouse_t*)(uintptr_t)out;
    int x, y, b;
    mouse_get(&x, &y, &b);
    if (aode_active()) aode_mouse(&x, &y, &b);
    m->x = x;
    m->y = y;
    m->buttons = b;
    return 0;
}

int sys_window(uint64_t title, int w, int h) {
    long len = user_str_len(title);
    if (len < 0 || !aode_active()) return -1;
    char s[32];
    if (len > 31) len = 31;
    for (long i = 0; i < len; i++) s[i] = ((const char*)(uintptr_t)title)[i];
    s[len] = '\0';
    return aode_window(s, w, h);
}

int sys_window_size(void) {
    int w, h;
    return aode_active() && aode_window_size(&w, &h) == 0 ? w << 16 | h : -1;
}
