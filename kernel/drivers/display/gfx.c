/* Pixels, rectangles and 8x16 glyphs on the linear framebuffer */
#include "gfx.h"
#include "bootinfo.h"
#include "display_internal.h"
#include "string.h"
#include "entropy.h"

static volatile uint8_t* fb;
static uint32_t pitch, width, height;
static uint8_t font[256 * 16];
static int dirty;

static void fill_rect(int x, int y, int w, int h, uint32_t rgb);

/* The pointer: an arrow, 'X' outline, '.' fill, ' ' see-through */
#define CUR_W 11
#define CUR_H 17
static const char* const arrow[CUR_H] = {
    "X          ", "XX         ", "X.X        ", "X..X       ", "X...X      ", "X....X     ",
    "X.....X    ", "X......X   ", "X.......X  ", "X........X ", "X.....XXXXX", "X..X..X    ",
    "X.X X..X   ", "XX  X..X   ", "X    X..X  ", "     X..X  ", "      XX   ",
};
static int cur_x, cur_y, cur_on;
static uint32_t under[CUR_H][CUR_W];      /* the pixels the pointer covers */

/* The bootloader marked the framebuffer's pages as PAT entry 4 (when the CPU has a PAT).
 * Make that entry write-combining: drawing a glyph then costs a burst, not 128 uncached stores. */
static void write_combine(void) {
    uint32_t eax = 1, ebx, ecx, edx;
    asm volatile("cpuid" : "+a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx));
    if (!(edx & (1u << 16))) return;

    uint32_t lo, hi;
    asm volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(0x277));
    hi = (hi & ~0xFFu) | 0x01;                       /* entry 4 = write-combining */
    asm volatile("wbinvd; wrmsr" :: "a"(lo), "d"(hi), "c"(0x277) : "memory");
    asm volatile("mov %%cr3, %%rax; mov %%rax, %%cr3" ::: "rax", "memory");
}

int gfx_init(void) {
    const volatile boot_video_t* v = BOOT_VIDEO;
    if (!v->graphics || v->bpp != 32) return 0;

    memcpy(font, BOOT_FONT, sizeof font);
    add_cyrillic(font);
    if (v->fb_addr >= 0x80000000u) write_combine();
    fb = (volatile uint8_t*)(uintptr_t)v->fb_addr;
    pitch = v->pitch;
    width = v->width;
    height = v->height;
    cur_on = 0;
    fill_rect(0, 0, width, height, 0);
    return 1;
}

const uint8_t* gfx_font(void) { return font; }
int gfx_width(void) { return width; }
int gfx_height(void) { return height; }

static void fill_rect(int x, int y, int w, int h, uint32_t rgb) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > (int)width) w = width - x;
    if (y + h > (int)height) h = height - y;
    for (int j = 0; j < h; j++) {
        volatile uint32_t* line = (volatile uint32_t*)(fb + (uint32_t)(y + j) * pitch) + x;
        for (int i = 0; i < w; i++) line[i] = rgb;
    }
}

static void draw_char(int x, int y, unsigned char c, uint32_t fg, uint32_t bg) {
    if (x < 0 || y < 0 || x + 8 > (int)width || y + 16 > (int)height) return;

    const uint8_t* glyph = font + c * 16;
    volatile uint8_t* line = fb + (uint32_t)y * pitch + (uint32_t)x * 4;
    for (int j = 0; j < 16; j++, line += pitch) {
        volatile uint32_t* p = (volatile uint32_t*)line;
        for (int i = 0; i < 8; i++) p[i] = (glyph[j] & (0x80 >> i)) ? fg : bg;
    }
}

static void blit(int x, int y, int w, int h, const uint32_t* pixels) {
    int skip_x = x < 0 ? -x : 0, skip_y = y < 0 ? -y : 0;
    int cols = (x + w > (int)width ? (int)width - x : w) - skip_x;
    int rows = (y + h > (int)height ? (int)height - y : h) - skip_y;
    for (int j = 0; j < rows; j++) {
        const uint32_t* src = pixels + (uint64_t)(skip_y + j) * w + skip_x;
        volatile uint32_t* dst = (volatile uint32_t*)(fb + (uint32_t)(y + skip_y + j) * pitch) + x + skip_x;
        for (int i = 0; i < cols; i++) dst[i] = src[i];
    }
}

static volatile uint32_t* pixel(int x, int y) {
    return (volatile uint32_t*)(fb + (uint32_t)y * pitch) + x;
}

static void cursor_hide(void) {
    for (int j = 0; j < CUR_H; j++)
        for (int i = 0; i < CUR_W; i++)
            if (cur_x + i < (int)width && cur_y + j < (int)height && arrow[j][i] != ' ')
                *pixel(cur_x + i, cur_y + j) = under[j][i];
}

static void cursor_show(void) {
    for (int j = 0; j < CUR_H; j++)
        for (int i = 0; i < CUR_W; i++)
            if (cur_x + i < (int)width && cur_y + j < (int)height && arrow[j][i] != ' ') {
                under[j][i] = *pixel(cur_x + i, cur_y + j);
                *pixel(cur_x + i, cur_y + j) = arrow[j][i] == 'X' ? 0x000000 : 0xFFFFFF;
            }
}

/* Every drawing call runs with interrupts off (the mouse and the status bar
 * draw from interrupts) and lifts the pointer off the pixels it touches. */
static int begin(int x, int y, int w, int h, uint64_t* flags) {
    *flags = arch_irq_save();
    int hit = cur_on && x < cur_x + CUR_W && cur_x < x + w && y < cur_y + CUR_H && cur_y < y + h;
    if (hit) cursor_hide();
    return hit;
}

static void end(int hit, uint64_t flags) {
    if (hit) cursor_show();
    arch_irq_restore(flags);
}

void gfx_fill_rect(int x, int y, int w, int h, uint32_t rgb) {
    if (!fb) return;
    uint64_t f;
    int hit = begin(x, y, w, h, &f);
    fill_rect(x, y, w, h, rgb);
    end(hit, f);
}

void gfx_draw_char(int x, int y, unsigned char c, uint32_t fg, uint32_t bg) {
    if (!fb) return;
    uint64_t f;
    int hit = begin(x, y, 8, 16, &f);
    draw_char(x, y, c, fg, bg);
    end(hit, f);
}

void gfx_draw_string(int x, int y, const char* s, uint32_t fg, uint32_t bg) {
    for (uint32_t u; *s; x += 8) {
        s += utf8_next(s, UTF8_MAX, &u);
        gfx_draw_char(x, y, glyph_of(u), fg, bg);
    }
}

void gfx_blit(int x, int y, int w, int h, const uint32_t* pixels) {
    if (!fb || w <= 0 || h <= 0) return;
    uint64_t f;
    int hit = begin(x, y, w, h, &f);
    blit(x, y, w, h, pixels);
    end(hit, f);
}

void gfx_cursor_move(int x, int y) {
    if (!fb) return;
    uint64_t f = arch_irq_save();
    if (cur_on) cursor_hide();
    cur_x = x;
    cur_y = y;
    cur_on = 1;
    cursor_show();
    arch_irq_restore(f);
}

void gfx_mark_dirty(void) { dirty = 1; }

int gfx_take_dirty(void) {
    int d = dirty;
    dirty = 0;
    return d;
}
