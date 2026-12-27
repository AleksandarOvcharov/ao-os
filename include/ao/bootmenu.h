#ifndef AO_BOOTMENU_H
#define AO_BOOTMENU_H

/* Between the kernel (kernel/window/bootmenu.c) and the boot menu, which is a part of the desktop's program
 * (apps/desktop/aode/core/bootmenu.c): "aode menu WHAT COLOR SCREENS". WHAT is chosen when it opens, COLOR is the
 * wallpaper's (a decimal number), SCREENS is 1 if the resolution can be changed. It ends with one of these. */

#define MENU_SHELL   10
#define MENU_DESKTOP 11
#define MENU_INSTALL 12
#define MENU_SCREEN  20         /* and the number of the resolution: restart with it */

/* In the order of vbe_targets in bootloader/stage2/vbe.asm */
#define MENU_SCREENS { { 1920, 1080 }, { 1280, 1024 }, { 1024, 768 }, { 800, 600 }, { 640, 480 } }
#define MENU_SCREENS_COUNT 5

#endif
