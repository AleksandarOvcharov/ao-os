/* SYS_GETKEY, SYS_GFX_* and SYS_MOUSE: keys without waiting, drawing and the mouse */
#include "syscall_internal.h"
#include "gfx.h"
#include "mouse.h"
#include "keyboard.h"
#include "vga.h"
#include "aode.h"
#include "utf8.h"

#define TEXT_MAX 1024                    /* four bytes for a character: more than a screen is wide */

static int lo(uint64_t v) { return (int)(int32_t)(uint32_t)v; }
static int hi(uint64_t v) { return (int)(int32_t)(uint32_t)(v >> 32); }

int sys_getkey(void) {
    if (aode_is_desktop()) return keyboard_take();
    if (aode_has_window()) return aode_getkey();
    process_t* self = process_get_current();
    if (!self || !process_is_foreground(self->pid)) return 0;
    return keyboard_getchar();
}

int sys_gfx_info(uint64_t out) {
    if (!gfx_width()) return -1;
    if (!user_out_ok(out, sizeof(ao_screen_t))) return -1;
    int w = gfx_width(), h = gfx_height();
    if (aode_draws() && aode_screen(&w, &h) != 0) return -1;
    ao_screen_t s = { .width = w, .height = h };
    return copy_to_user(out, &s, sizeof s);
}

static void draws_to(int64_t bottom) {
    process_t* self = process_get_current();
    gfx_mark_dirty();
    if (self && process_is_foreground(self->pid)) terminal_status_cover(bottom);
}

int sys_gfx_fill(uint64_t xy, uint64_t wh, uint32_t rgb) {
    if (!gfx_width()) return -1;
    if (aode_draws()) return aode_fill(lo(xy), hi(xy), lo(wh), hi(wh), rgb & 0xFFFFFF);
    draws_to((int64_t)hi(xy) + hi(wh));
    gfx_fill_rect(lo(xy), hi(xy), lo(wh), hi(wh), rgb & 0xFFFFFF);
    return 0;
}

int sys_gfx_text(uint64_t xy, uint64_t text, uint64_t colors) {
    if (!gfx_width()) return -1;
    long len = user_str_len(text);
    if (len < 0) return -1;
    char s[TEXT_MAX];
    if (len > TEXT_MAX) len = TEXT_MAX;
    if (copy_from_user(s, text, (uint64_t)len) != 0) return -1;
    if (len == TEXT_MAX) len = utf8_cut(s, TEXT_MAX - 1);
    s[len] = '\0';
    if (aode_draws()) return aode_text(lo(xy), hi(xy), s, (int)len, (uint32_t)colors & 0xFFFFFF, (uint32_t)(colors >> 32) & 0xFFFFFF);
    draws_to((int64_t)hi(xy) + 16);
    gfx_draw_string(lo(xy), hi(xy), s, (uint32_t)colors & 0xFFFFFF, (uint32_t)(colors >> 32) & 0xFFFFFF);
    return 0;
}

int sys_gfx_blit(uint64_t xy, uint64_t wh, uint64_t pixels) {
    int w = lo(wh), h = hi(wh);
    if (!gfx_width() || w <= 0 || h <= 0 || w > 4096 || h > 4096) return -1;
    if (!user_buf_ok(pixels, (uint64_t)w * h * 4)) return -1;
    if (aode_draws()) return aode_blit(lo(xy), hi(xy), w, h, (const uint32_t*)(uintptr_t)pixels);
    draws_to((int64_t)hi(xy) + h);
    user_access_begin();
    gfx_blit(lo(xy), hi(xy), w, h, (const uint32_t*)(uintptr_t)pixels);
    user_access_end();
    return 0;
}

int sys_put_cell(int row, int col, uint32_t cell) {
    process_t* self = process_get_current();
    if (!self || !process_is_foreground(self->pid)) return -1;
    gfx_mark_dirty();                        /* redraw the terminal when the program ends */
    terminal_put_cell(row, col, (cell & 0xFF) | (cell >> 16) << 8, (uint8_t)(cell >> 8));        /* the color lies in between: programs from before UTF-8 */
    return 0;
}

int sys_mouse_event(uint64_t out) {
    if (!user_out_ok(out, sizeof(mouse_event_t))) return -1;
    mouse_event_t e;
    process_t* self = process_get_current();
    int have = aode_draws() ? aode_mouse_event(&e) : aode_is_desktop() || (self && process_is_foreground(self->pid)) ? mouse_next_event(&e) : 0;
    return have > 0 && copy_to_user(out, &e, sizeof e) != 0 ? -1 : have;
}

int sys_mouse(uint64_t out) {
    int x, y, b;
    mouse_get(&x, &y, &b);
    if (aode_draws()) aode_mouse(&x, &y, &b);
    ao_mouse_t m = { .x = x, .y = y, .buttons = b };
    return copy_to_user(out, &m, sizeof m);
}
