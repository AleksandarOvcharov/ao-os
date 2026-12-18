/* PS/2 mouse: three-byte packets on IRQ12 move the pointer */
#include "mouse.h"
#include "io.h"
#include "idt.h"
#include "gfx.h"
#include "vga.h"
#include "entropy.h"

#define PS2_TIMEOUT 100000

static volatile int mx, my, mbuttons;
static int max_x = 639, max_y = 399;
static uint8_t packet[3];
static int cycle;

static int wait_input(void) {               /* until the controller takes a byte */
    for (int i = 0; i < PS2_TIMEOUT; i++) if (!(inb(0x64) & 0x02)) return 0;
    return -1;
}

static int wait_output(void) {              /* until it has a byte for us */
    for (int i = 0; i < PS2_TIMEOUT; i++) if (inb(0x64) & 0x01) return 0;
    return -1;
}

static void command(uint8_t cmd) {
    if (wait_input() == 0) outb(0x64, cmd);
}

static void send_mouse(uint8_t b) {
    command(0xD4);                          /* the next data byte goes to the mouse */
    if (wait_input() == 0) outb(0x60, b);
    if (wait_output() == 0) inb(0x60);      /* its acknowledgement */
}

void mouse_init(void) {
    /* The keyboard interrupt would take the controller's answers off port 0x60. */
    uint64_t flags = arch_irq_save();
    command(0xA8);                          /* enable the second port */
    command(0x20);
    if (wait_output() != 0) { arch_irq_restore(flags); return; }
    uint8_t config = inb(0x60);
    config |= 0x02;                         /* IRQ12 on */
    config &= (uint8_t)~0x20;               /* the mouse clock on */
    command(0x60);
    if (wait_input() == 0) outb(0x60, config);

    send_mouse(0xF6);                       /* defaults */
    send_mouse(0xF4);                       /* send packets */
    arch_irq_restore(flags);

    if (gfx_width()) {
        max_x = gfx_width() - 1;
        max_y = gfx_height() - 1;
    }
    mx = max_x / 2;
    my = max_y / 2;
    idt_unmask_irq(12);
}

void mouse_irq_handler(void) {
    uint8_t status = inb(0x64);
    if (!(status & 0x01)) return;
    uint8_t b = inb(0x60);
    if (!(status & 0x20)) return;           /* a keyboard byte, not ours */
    entropy_event(ENTROPY_KEYBOARD);

    if (cycle == 0 && !(b & 0x08)) return;  /* out of step: wait for a first byte */
    packet[cycle++] = b;
    if (cycle < 3) return;
    cycle = 0;
    if (packet[0] & 0xC0) return;           /* overflow: the motion is garbage */

    int dx = packet[1] - ((packet[0] & 0x10) ? 256 : 0);
    int dy = packet[2] - ((packet[0] & 0x20) ? 256 : 0);
    int x = mx + dx, y = my - dy;           /* the mouse counts up as it moves away */
    mx = x < 0 ? 0 : (x > max_x ? max_x : x);
    my = y < 0 ? 0 : (y > max_y ? max_y : y);
    mbuttons = packet[0] & 0x07;
    gfx_cursor_move(mx, my);
}

void mouse_get(int* x, int* y, int* buttons) {
    *x = mx;
    *y = my;
    *buttons = mbuttons;
}
