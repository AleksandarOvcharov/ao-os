#ifndef BOOTINFO_H
#define BOOTINFO_H

#include <stdint.h>

/* What the bootloader (stage2/vbe.asm) leaves in low memory about the screen. */
typedef struct __attribute__((packed)) {
    uint32_t fb_addr;
    uint16_t pitch;     /* bytes per line */
    uint16_t width;
    uint16_t height;
    uint8_t  bpp;
    uint8_t  graphics;  /* 1: framebuffer and font are valid, 0: text mode */
} boot_video_t;

#define BOOT_VIDEO  ((const volatile boot_video_t*)0x7010)
#define BOOT_ACPI   ((const volatile uint64_t*)0x7020)      /* the ACPI tables' root, from the UEFI loader; 0: look for it */
#define BOOT_FONT   ((const uint8_t*)0x70000)   /* 256 glyphs of 8x16 */

#endif
