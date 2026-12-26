/* Finding the devices, setting them up and noticing when they are gone */
#include "usb_internal.h"
#include "disk.h"
#include "klog.h"
#include "process.h"
#include "timer.h"

/* A port of the controller (PORTSC) */
#define PORT_CONNECTED (1u << 0)
#define PORT_ENABLED   (1u << 1)
#define PORT_RESET     (1u << 4)
#define PORT_C_CONNECT (1u << 17)
#define PORT_C_RESET   (1u << 21)
#define PORT_CHANGES   0x00FE0000u          /* written as 1 to clear them */
#define PORT_KEEP      0x0E00C3E0u          /* what may be written back as it was read */

usb_device_t usb_devices[USB_DEVICES];

/* The only waiting that lets others run. */
void usb_sleep(uint32_t ticks) {
    if (process_get_current()->pid) process_sleep_ticks(ticks);
    else timer_wait(ticks);
}

usb_device_t* usb_child(const usb_device_t* hub, int port) {
    for (int i = 0; i < USB_DEVICES; i++) if (usb_devices[i].hc && usb_devices[i].parent == hub && usb_devices[i].port == port) return &usb_devices[i];
    return 0;
}

static usb_device_t* on_root(const xhci_t* hc, int port) {
    for (int i = 0; i < USB_DEVICES; i++)
        if (usb_devices[i].hc == hc && !usb_devices[i].parent && usb_devices[i].port == port) return &usb_devices[i];
    return 0;
}

static int kind_of(const uint8_t* interface) {
    uint32_t what = (uint32_t)interface[5] << 16 | (uint32_t)interface[6] << 8 | interface[7];
    if (what == 0x030101) return KIND_KEYBOARD;
    if (what == 0x030102) return KIND_MOUSE;
    if (what == 0x080650) return KIND_DISK;
    return interface[5] == 9 ? KIND_HUB : KIND_OTHER;
}

static int log2_of(uint32_t n) { int r = 0; while (n >>= 1) r++; return r; }

/* Picks the endpoints that a driver here can use: the input of keyboards and mice, both ways of a disk. */
static void choose_endpoints(usb_device_t* d, const uint8_t* config, int size) {
    int kind = KIND_OTHER, interface = 0, n = 1;
    for (int at = 0; at + 2 <= size && config[at] >= 2 && at + config[at] <= size; at += config[at]) {
        const uint8_t* p = config + at;
        if (p[1] == 4 && p[0] >= 9) {
            kind = p[3] == 0 ? kind_of(p) : KIND_OTHER;         /* only the first setting of an interface */
            interface = p[2];
        }
        if (p[1] != 5 || p[0] < 7 || n == USB_ENDPOINTS) continue;
        int type = p[3] & 3, in = p[2] >> 7;
        if (!(kind == KIND_DISK ? type == 2 : (kind == KIND_KEYBOARD || kind == KIND_MOUSE) && type == 3 && in)) continue;
        usb_endpoint_t* ep = &d->ep[n++];
        ep->address = p[2];
        ep->dci = (uint8_t)((p[2] & 15) * 2 + in);
        ep->packet = (uint16_t)((p[4] | p[5] << 8) & 0x7FF);
        ep->type = (uint8_t)type;
        ep->interface = (uint8_t)interface;
        ep->kind = (uint8_t)kind;
        if (type == 3) {
            int every = p[6] ? p[6] : 1;
            int i = d->speed == SPEED_FULL || d->speed == SPEED_LOW ? log2_of((uint32_t)every * 8) : every - 1;
            ep->interval = (uint8_t)(i > 15 ? 15 : i);
        }
        if (kind != KIND_DISK) kind = KIND_OTHER;               /* one is enough */
    }
}

static int set_up(usb_device_t* d) {
    uint8_t desc[18];
    static uint8_t config[1024];                /* only the scan comes here */
    if (device_address(d) != 0) return -1;
    usb_sleep(2);
    if (usb_control(d, 0x80, 6, 0x0100, 0, desc, 8) != 0) return -1;
    if (d->speed == SPEED_FULL && desc[7] > 8 && device_set_packet(d, desc[7]) != 0) return -1;
    if (usb_control(d, 0x80, 6, 0x0100, 0, desc, 18) != 0) return -1;
    d->vendor = (uint16_t)(desc[8] | desc[9] << 8);
    d->product = (uint16_t)(desc[10] | desc[11] << 8);

    if (usb_control(d, 0x80, 6, 0x0200, 0, config, 9) != 0) return -1;
    int size = config[2] | config[3] << 8, number = config[5];
    if (size > (int)sizeof config) size = sizeof config;
    if (usb_control(d, 0x80, 6, 0x0200, 0, config, (uint16_t)size) != 0) return -1;
    choose_endpoints(d, config, size);
    if (device_add_endpoints(d) != 0 || usb_control(d, 0x00, 9, (uint16_t)number, 0, 0, 0) != 0) return -1;

    /* What fails from here on stays, unused: it would not get better. */
    if (desc[4] == 9) hub_attach(d);
    for (int i = 1; i < USB_ENDPOINTS; i++)
        if (d->ep[i].kind == KIND_KEYBOARD || d->ep[i].kind == KIND_MOUSE) hid_attach(d, &d->ep[i]);
    if (d->ep[1].kind == KIND_DISK) storage_attach(d);
    return 0;
}

int usb_attach(xhci_t* hc, usb_device_t* hub, int port, int speed) {
    usb_device_t* d = 0;
    for (int i = 0; i < USB_DEVICES && !d; i++) if (!usb_devices[i].hc) d = &usb_devices[i];
    if (!d) return -1;
    memset(d, 0, sizeof *d);
    d->parent = hub;
    d->port = d->root_port = (uint8_t)port;
    d->speed = (uint8_t)speed;
    if (hub) {
        d->root_port = hub->root_port;
        d->depth = (uint8_t)(hub->depth + 1);
        d->route = hub->route | (uint32_t)port << (4 * hub->depth);
        if (speed == SPEED_FULL || speed == SPEED_LOW) {
            d->tt_slot = hub->speed == SPEED_HIGH ? hub->slot : hub->tt_slot;
            d->tt_port = hub->speed == SPEED_HIGH ? (uint8_t)port : hub->tt_port;
        }
    }
    d->hc = hc;
    if (set_up(d) == 0) return 0;
    usb_detach(d);
    return -1;
}

void usb_detach(usb_device_t* d) {
    for (int i = 0; i < USB_DEVICES; i++) if (usb_devices[i].hc && usb_devices[i].parent == d) usb_detach(&usb_devices[i]);
    storage_detach(d);
    hid_detach(d);
    device_free(d);
}

/* 0, or -1 if the port does not come up. */
static int reset(volatile uint32_t* port) {
    usb_sleep(10);                              /* the plug is still being pushed in */
    if (*port & PORT_ENABLED) return 0;         /* USB 3 needs no reset */
    *port = (*port & PORT_KEEP) | PORT_RESET;
    for (int i = 0; i < 25 && !(*port & PORT_C_RESET); i++) usb_sleep(2);
    *port = (*port & PORT_KEEP) | (PORT_CHANGES & ~PORT_C_CONNECT);
    usb_sleep(2);
    return *port & PORT_ENABLED ? 0 : -1;
}

static void scan_ports(xhci_t* hc) {
    for (int p = 1; p <= hc->ports && !hc->dead; p++) {
        volatile uint32_t* port = xhci_port(hc, p);
        uint32_t s = *port;
        if (s == 0xFFFFFFFF) { hc->dead = 1; return; }
        usb_device_t* d = on_root(hc, p);
        if (s & PORT_C_CONNECT) {
            *port = (s & PORT_KEEP) | PORT_C_CONNECT;
            hc->failed[p] = 0;
        }
        if (d && (!(s & PORT_CONNECTED) || s & PORT_C_CONNECT)) { usb_detach(d); d = 0; }
        if (!(s & PORT_CONNECTED) || d || hc->failed[p] == 3) continue;
        if (reset(port) != 0 || usb_attach(hc, 0, p, (*port >> 10) & 15) != 0) hc->failed[p]++;
    }
}

static void scan(void) {
    for (int i = 0; i < xhci_count; i++) if (!xhci_controllers[i].dead) scan_ports(&xhci_controllers[i]);
    for (int i = 0; i < USB_DEVICES; i++) {
        usb_device_t* d = &usb_devices[i];
        if (!d->hc || d->hc->dead) continue;
        if (d->ports) hub_scan(d);
        for (int e = 1; d->hc && e < USB_ENDPOINTS; e++)
            if (d->ep[e].halted && usb_unhalt(d, &d->ep[e]) == 0) usb_listen(d, &d->ep[e]);
    }
}

void usb_init(void) {
    xhci_find();
    if (!xhci_count) return;
    /* A stick needs a moment after the reset. It is worth waiting for if AO OS came from it. */
    for (int i = 0; i < 15; i++) {
        usb_sleep(20);
        scan();
        if (i && disk_boot() != DISK_NONE) break;
    }
    klog_info("USB ready");
}

static void usb_main(void) {
    for (;;) {
        scan();
        usb_sleep(20);
    }
}

void usb_start(void) {
    if (!xhci_count) return;
    process_t* p = process_create("usb", (uint64_t)(uintptr_t)usb_main, 0);
    if (!p) return;
    process_detach(p->pid);
    process_activate(p->pid);
}

void usb_tick(void) {
    for (int i = 0; i < xhci_count; i++) xhci_poll(&xhci_controllers[i]);
    if (xhci_count) hid_tick();
}

static char* put(char* p, const char* end, const char* s) { while (*s && p < end) *p++ = *s++; return p; }

static char* put_hex(char* p, const char* end, uint16_t n) {
    for (int i = 12; i >= 0 && p < end; i -= 4) *p++ = "0123456789abcdef"[(n >> i) & 15];
    return p;
}

int usb_describe(int n, char* line, int max) {
    static const char* const kinds[] = { "other", "keyboard", "mouse", "disk", "hub" };
    static const char* const speeds[] = { "?", "12 Mbit", "1.5 Mbit", "480 Mbit", "5 Gbit" };
    for (int i = 0; i < USB_DEVICES; i++) {
        const usb_device_t* d = &usb_devices[i];
        if (!d->hc || n--) continue;
        const char* end = line + max - 1;
        char* p = put(put_hex(put(put_hex(line, end, d->vendor), end, ":"), end, d->product), end, "  ");
        p = put(p, end, d->speed > SPEED_SUPER ? "10 Gbit" : speeds[d->speed]);
        int any = d->ports != 0;
        if (any) p = put(p, end, "  hub");
        for (int e = 1; e < USB_ENDPOINTS; e++)
            if (d->ep[e].kind && !(d->ep[e].kind == KIND_DISK && e > 1)) { p = put(put(p, end, "  "), end, kinds[d->ep[e].kind]); any = 1; }
        if (!any) p = put(p, end, "  other");
        *p = '\0';
        return 1;
    }
    return 0;
}
