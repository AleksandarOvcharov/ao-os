/* Framebuffer text: draws the terminal's cells with the BIOS 8x16 font that the bootloader saved */
#include "vga.h"
#include "bootinfo.h"
#include "string.h"
#include "display_internal.h"

int fb_active;

static volatile uint8_t* fb;
static uint32_t pitch, x0, y0;
static uint8_t font[256 * 16];
static uint16_t shown[TERM_MAX_HEIGHT][TERM_MAX_WIDTH];   /* what is on the screen now */

/* The 16 text-mode colors as 0x00RRGGBB */
static const uint32_t palette[16] = {
    0x000000, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA,
    0x555555, 0x5555FF, 0x55FF55, 0x55FFFF, 0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF,
};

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

int fb_init(void) {
    const volatile boot_video_t* v = BOOT_VIDEO;
    if (!v->graphics || v->bpp != 32) return 0;

    memcpy(font, BOOT_FONT, sizeof font);
    if (v->fb_addr >= 0x80000000u) write_combine();
    fb = (volatile uint8_t*)(uintptr_t)v->fb_addr;
    pitch = v->pitch;
    term_cols = v->width / 8;
    term_rows = v->height / 16;
    if (term_cols > TERM_MAX_WIDTH) term_cols = TERM_MAX_WIDTH;
    if (term_rows > TERM_MAX_HEIGHT) term_rows = TERM_MAX_HEIGHT;
    x0 = (v->width - term_cols * 8) / 2;
    y0 = (v->height - term_rows * 16) / 2;

    for (uint32_t y = 0; y < v->height; y++) {
        volatile uint32_t* line = (volatile uint32_t*)(fb + y * pitch);
        for (uint32_t x = 0; x < v->width; x++) line[x] = 0;
    }
    memset(shown, 0, sizeof shown);
    fb_active = 1;
    return 1;
}

void fb_cell(int row, int col, uint16_t entry) {
    if (shown[row][col] == entry) return;
    shown[row][col] = entry;

    const uint8_t* glyph = font + (entry & 0xFF) * 16;
    uint32_t fg = palette[(entry >> 8) & 15];
    uint32_t bg = palette[(entry >> 12) & 15];
    volatile uint8_t* line = fb + (y0 + row * 16) * pitch + (x0 + col * 8) * 4;

    for (int y = 0; y < 16; y++, line += pitch) {
        volatile uint32_t* p = (volatile uint32_t*)line;
        for (int x = 0; x < 8; x++) p[x] = (glyph[y] & (0x80 >> x)) ? fg : bg;
    }
}
