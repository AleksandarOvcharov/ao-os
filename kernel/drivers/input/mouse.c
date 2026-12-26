/* PS/2 mouse: packets (four bytes with a wheel) on IRQ12 move the pointer */
#include "mouse.h"
#include "keyboard.h"
#include "io.h"
#include "smp.h"
#include "idt.h"
#include "gfx.h"
#include "vga.h"
#include "entropy.h"
#include "display_internal.h"

#define PS2_TIMEOUT 100000

static volatile int mx, my, mbuttons;
static int max_x = 639, max_y = 399;
static uint8_t packet[4];
static int cycle, packet_size = 3;

#define QUEUE_SIZE 64
static mouse_event_t queue[QUEUE_SIZE];
static volatile int q_head, q_tail;          /* the interrupt fills, a system call empties */

static void push(int type, int button) {
    int col, row;
    terminal_cell_at(mx, my, &col, &row);
    mouse_event_t e = { type, mx, my, col, row, mbuttons, button };
    /* Moves pile up: fold them into the move still waiting at the end. */
    int last = (q_head + QUEUE_SIZE - 1) % QUEUE_SIZE;
    if (type == 1 && q_head != q_tail && queue[last].type == 1) { queue[last] = e; return; }
    int next = (q_head + 1) % QUEUE_SIZE;
    if (next == q_tail) return;              /* full: the newest is dropped */
    queue[q_head] = e;
    q_head = next;
}

int mouse_next_event(mouse_event_t* out) {
    uint64_t flags = arch_irq_save();
    int have = q_tail != q_head;
    if (have) {
        *out = queue[q_tail];
        q_tail = (q_tail + 1) % QUEUE_SIZE;
    }
    arch_irq_restore(flags);
    return have;
}

void mouse_flush(void) {
    uint64_t flags = arch_irq_save();
    q_tail = q_head;
    arch_irq_restore(flags);
}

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

static void set_rate(uint8_t rate) {
    send_mouse(0xF3);
    send_mouse(rate);
}

void mouse_init(void) {
    if (gfx_width()) {
        max_x = gfx_width() - 1;
        max_y = gfx_height() - 1;
    }
    mx = max_x / 2;
    my = max_y / 2;
    if (inb(0x64) == 0xFF) return;          /* no controller: the mouse is on USB */

    /* The keyboard interrupt would take the controller's answers off port 0x60. */
    uint64_t flags = arch_irq_save();
    command(0xAD);                          /* keyboard off: a key pressed now would pass for an answer */
    ps2_drain();
    command(0xA8);                          /* enable the second port */
    command(0x20);
    if (wait_output() != 0) { command(0xAE); arch_irq_restore(flags); return; }
    uint8_t config = inb(0x60);
    config |= 0x02;                         /* IRQ12 on */
    config &= (uint8_t)~0x20;               /* the mouse clock on (the keyboard's stays off until the end) */
    command(0x60);
    if (wait_input() == 0) outb(0x60, config);

    send_mouse(0xF6);                       /* defaults */
    set_rate(200);                          /* this sequence turns the wheel on (IntelliMouse) */
    set_rate(100);
    set_rate(80);
    send_mouse(0xF2);                       /* which mouse now? 3: with a wheel */
    if (wait_output() == 0 && inb(0x60) == 3) packet_size = 4;
    set_rate(200);                          /* 200 reports a second instead of 100 */
    send_mouse(0xF4);                       /* send packets */
    command(0xAE);                          /* keyboard on again */
    arch_irq_restore(flags);
    idt_unmask_irq(12);
}

static void take_byte(void) {
    if ((inb(0x64) & 0x21) != 0x21) return; /* none, or a keyboard byte: reading it here would lose a key */
    uint8_t b = inb(0x60);

    if (cycle == 0 && !(b & 0x08)) return;  /* out of step: wait for a first byte */
    packet[cycle++] = b;
    if (cycle < packet_size) return;
    cycle = 0;
    if (packet[0] & 0xC0) return;           /* overflow: the motion is garbage */

    int dx = packet[1] - ((packet[0] & 0x10) ? 256 : 0);
    int dy = packet[2] - ((packet[0] & 0x20) ? 256 : 0);
    mouse_moved(dx, -dy, packet[0] & 0x07, packet_size == 4 ? (int8_t)packet[3] : 0);     /* it counts up as it moves away */
}

void mouse_irq_handler(void) {
    common_lock();
    take_byte();
    common_unlock();
}

void mouse_moved(int dx, int dy, int buttons, int wheel) {
    entropy_event(ENTROPY_KEYBOARD);
    int x = mx + dx, y = my + dy;
    int old_x = mx, old_y = my, old_buttons = mbuttons;
    mx = x < 0 ? 0 : (x > max_x ? max_x : x);
    my = y < 0 ? 0 : (y > max_y ? max_y : y);
    mbuttons = buttons;
    gfx_cursor_move(mx, my);

    if (mx != old_x || my != old_y) push(1, 0);
    for (int b = 1; b <= 4; b <<= 1) {
        if ((mbuttons & b) && !(old_buttons & b)) push(2, b);
        if (!(mbuttons & b) && (old_buttons & b)) push(3, b);
    }
    if (wheel) push(4, wheel > 0 ? 1 : -1);
}

void mouse_get(int* x, int* y, int* buttons) {
    *x = mx;
    *y = my;
    *buttons = mbuttons;
}
