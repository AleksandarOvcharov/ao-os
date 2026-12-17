/* Pixels, rectangles and 8x16 glyphs on the linear framebuffer */
#include "gfx.h"
#include "bootinfo.h"
#include "string.h"

static volatile uint8_t* fb;
static uint32_t pitch, width, height;
static uint8_t font[256 * 16];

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
    if (v->fb_addr >= 0x80000000u) write_combine();
    fb = (volatile uint8_t*)(uintptr_t)v->fb_addr;
    pitch = v->pitch;
    width = v->width;
    height = v->height;
    gfx_fill_rect(0, 0, width, height, 0);
    return 1;
}

int gfx_width(void) { return width; }
int gfx_height(void) { return height; }

void gfx_fill_rect(int x, int y, int w, int h, uint32_t rgb) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > (int)width) w = width - x;
    if (y + h > (int)height) h = height - y;
    for (int j = 0; j < h; j++) {
        volatile uint32_t* line = (volatile uint32_t*)(fb + (uint32_t)(y + j) * pitch) + x;
        for (int i = 0; i < w; i++) line[i] = rgb;
    }
}

void gfx_draw_char(int x, int y, unsigned char c, uint32_t fg, uint32_t bg) {
    if (x < 0 || y < 0 || x + 8 > (int)width || y + 16 > (int)height) return;

    const uint8_t* glyph = font + c * 16;
    volatile uint8_t* line = fb + (uint32_t)y * pitch + (uint32_t)x * 4;
    for (int j = 0; j < 16; j++, line += pitch) {
        volatile uint32_t* p = (volatile uint32_t*)line;
        for (int i = 0; i < 8; i++) p[i] = (glyph[j] & (0x80 >> i)) ? fg : bg;
    }
}

void gfx_draw_string(int x, int y, const char* s, uint32_t fg, uint32_t bg) {
    for (; *s; s++, x += 8) gfx_draw_char(x, y, (unsigned char)*s, fg, bg);
}
