/* Hubs. shortcut: the USB 3 half of a USB 3 hub is not used, so a USB 3 stick needs a port of the
 * computer; add SET_HUB_DEPTH and the USB 3 port states when that is missed. */
#include "usb_internal.h"
#include "timer.h"

enum { PORT_RESET = 4, PORT_POWER = 8, C_CONNECTION = 16, C_RESET = 20 };

static int feature(usb_device_t* d, int set, int what, int port) {
    return usb_control(d, 0x23, set ? 3 : 1, (uint16_t)what, (uint16_t)port, 0, 0);
}

/* The state in the low half, what has changed in the high half; -1 as a whole: no answer. */
static uint32_t port_status(usb_device_t* d, int port) {
    uint8_t s[4];
    if (usb_control(d, 0xA3, 0, 0, (uint16_t)port, s, 4) != 0) return 0xFFFFFFFF;
    return s[0] | (uint32_t)s[1] << 8 | (uint32_t)s[2] << 16 | (uint32_t)s[3] << 24;
}

int hub_attach(usb_device_t* d) {
    uint8_t desc[9];
    if (d->speed >= SPEED_SUPER || d->depth >= 5 || usb_control(d, 0xA0, 6, 0x2900, 0, desc, sizeof desc) != 0) return -1;
    d->ports = desc[2] > 15 ? 15 : desc[2];
    if (device_make_hub(d, (desc[3] >> 5) & 3) != 0) { d->ports = 0; return -1; }
    for (int p = 1; p <= d->ports; p++) feature(d, 1, PORT_POWER, p);
    usb_sleep(desc[5] * 2u / (1000 / TIMER_HZ) + 1);
    return 0;
}

static int reset(usb_device_t* d, int port) {
    usb_sleep(10);                              /* the plug is still being pushed in */
    if (feature(d, 1, PORT_RESET, port) != 0) return -1;
    uint32_t s = 0;
    for (int i = 0; i < 25 && !(s & 1u << C_RESET); i++) {
        usb_sleep(2);
        s = port_status(d, port);
        if (s == 0xFFFFFFFF) return -1;
    }
    feature(d, 0, C_RESET, port);
    usb_sleep(2);
    if (!(s & 2)) return -1;                    /* it was not enabled */
    return s & 1u << 9 ? SPEED_LOW : (s & 1u << 10 ? SPEED_HIGH : SPEED_FULL);
}

void hub_scan(usb_device_t* d) {
    for (int p = 1; p <= d->ports; p++) {
        uint32_t s = port_status(d, p);
        if (s == 0xFFFFFFFF) return;
        usb_device_t* child = usb_child(d, p);
        if (s & 1u << C_CONNECTION) {
            feature(d, 0, C_CONNECTION, p);
            d->failed &= ~(1u << p);
        }
        if (child && (!(s & 1) || s & 1u << C_CONNECTION)) { usb_detach(child); child = 0; }
        if (!(s & 1) || child || d->failed & 1u << p) continue;
        int speed = reset(d, p);
        if (speed < 0 || usb_attach(d->hc, d, p, speed) != 0) d->failed |= 1u << p;
    }
}
