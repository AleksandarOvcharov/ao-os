/* Keyboards and mice, in the simple form every one of them has for the BIOS.
 *
 * Keys become the scancodes of a PS/2 keyboard: layouts, Shift, Ctrl+C and the rest stay in one place. */
#include "usb_internal.h"
#include "keyboard.h"
#include "mouse.h"
#include "timer.h"

#define E0 0x80                 /* this key has 0xE0 in front */
#define REPEAT_AFTER (TIMER_HZ / 2)
#define REPEAT_EVERY (TIMER_HZ / 33)

static const uint8_t scancodes[] = {        /* from usage 4 (the letter a) */
    0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32, 0x31, 0x18, 0x19,     /* a-p */
    0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C,                                         /* q-z */
    0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B,                                         /* 1-0 */
    0x1C, 0x01, 0x0E, 0x0F, 0x39, 0x0C, 0x0D, 0x1A, 0x1B, 0x2B, 0x2B, 0x27, 0x28, 0x29, 0x33, 0x34, 0x35, 0x3A,
    0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40, 0x41, 0x42, 0x43, 0x44, 0x57, 0x58,                             /* F1-F12 */
    0, 0x46, 0, E0 | 0x52, E0 | 0x47, E0 | 0x49, E0 | 0x53, E0 | 0x4F, E0 | 0x51,                       /* Insert, Home... */
    E0 | 0x4D, E0 | 0x4B, E0 | 0x50, E0 | 0x48,                                                         /* the arrows */
    0x45, E0 | 0x35, 0x37, 0x4A, 0x4E, E0 | 0x1C, 0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47, 0x48, 0x49, 0x52, 0x53, 0x56,
};
static const uint8_t modifiers[8] = { 0x1D, 0x2A, 0x38, E0 | 0x5B, E0 | 0x1D, 0x36, E0 | 0x38, E0 | 0x5C };

static uint8_t repeating;       /* the scancode of the key held last, or 0 */
static uint32_t repeat_at;

static uint8_t scancode_of(uint8_t usage) {
    static const uint8_t volume[] = { E0 | 0x20, E0 | 0x30, E0 | 0x2E };        /* off, more, less */
    return usage >= 0x7F && usage <= 0x81 ? volume[usage - 0x7F] : usage >= 4 && usage - 4u < sizeof scancodes ? scancodes[usage - 4] : 0;
}

static void key(uint8_t code, int down) {
    if (!code) return;
    if (code & E0) keyboard_scancode(0xE0);
    keyboard_scancode((uint8_t)((code & 0x7F) | (down ? 0 : 0x80)));
}

static int has(const uint8_t* report, uint8_t usage) {
    for (int i = 2; i < 8; i++) if (report[i] == usage) return 1;
    return 0;
}

/* A report: the modifiers, one byte of nothing, and the keys that are down now, at most six. */
static void keyboard_input(usb_device_t* d, usb_endpoint_t* ep, const uint8_t* data, int len) {
    (void)d;
    if (len < 8 || data[2] == 1) return;        /* 1: more keys than it can tell */
    for (int i = 2; i < 8; i++) {
        if (!ep->held[i] || has(data, ep->held[i])) continue;
        uint8_t code = scancode_of(ep->held[i]);
        key(code, 0);
        if (code == repeating) repeating = 0;
    }
    for (int i = 0; i < 8; i++) if ((data[0] ^ ep->held[0]) >> i & 1) key(modifiers[i], data[0] >> i & 1);
    for (int i = 2; i < 8; i++) {
        uint8_t code = scancode_of(data[i]);
        if (!code || has(ep->held, data[i])) continue;
        key(code, 1);
        repeating = code;
        repeat_at = timer_get_ticks() + REPEAT_AFTER;
    }
    memcpy(ep->held, data, 8);
}

/* Buttons, right, down and, though the BIOS form does not promise it, the wheel. */
static void mouse_input(usb_device_t* d, usb_endpoint_t* ep, const uint8_t* data, int len) {
    (void)d; (void)ep;
    if (len >= 3) mouse_moved((int8_t)data[1], (int8_t)data[2], data[0] & 7, len > 3 ? -(int8_t)data[3] : 0);
}

void hid_tick(void) {
    if (!repeating || (int32_t)(timer_get_ticks() - repeat_at) < 0) return;
    repeat_at = timer_get_ticks() + REPEAT_EVERY;
    key(repeating, 1);
}

int hid_attach(usb_device_t* d, usb_endpoint_t* ep) {
    if (usb_control(d, 0x21, 0x0B, 0, ep->interface, 0, 0) != 0) return -1;      /* the BIOS form */
    usb_control(d, 0x21, 0x0A, 0, ep->interface, 0, 0);                          /* only when something changes; optional */
    ep->input = ep->kind == KIND_KEYBOARD ? keyboard_input : mouse_input;
    usb_listen(d, ep);
    return 0;
}

/* Pulled out with a key or a button down: nobody else will let it go. */
void hid_detach(usb_device_t* d) {
    static const uint8_t nothing[8];
    uint64_t flags = arch_irq_save();
    for (int i = 1; i < USB_ENDPOINTS; i++) {
        if (!d->ep[i].input) continue;
        d->ep[i].input(d, &d->ep[i], nothing, 8);
        d->ep[i].input = 0;
    }
    arch_irq_restore(flags);
}
