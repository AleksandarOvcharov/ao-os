/* xHCI: the USB controller of every PC since about 2012, for all speeds.
 *
 * It is polled, from the timer and while waiting, so nothing depends on how its interrupt is wired. */
#include "usb_internal.h"
#include "io.h"
#include "klog.h"
#include "pci.h"
#include "pmm.h"
#include "timer.h"
#include "vmm.h"

#define MAP_BASE  0xFFFF800000000000ull     /* away from anything a program can have */
#define MAP_SIZE  0x10000

/* Operational registers */
#define R_COMMAND 0x00
#define R_STATUS  0x04
#define R_CRCR    0x18
#define R_DCBAAP  0x30
#define R_CONFIG  0x38
#define R_PORTS   0x400
#define CMD_RUN   1u
#define CMD_RESET 2u
#define STS_HALTED    1u
#define STS_ERROR     4u
#define STS_NOT_READY 0x800u
#define PORT_CONNECTED (1u << 0)
#define PORT_POWER     (1u << 9)
#define PORT_C_CONNECT (1u << 17)
/* The first interrupter, in the runtime registers */
#define R_ERSTSZ  0x28
#define R_ERSTBA  0x30
#define R_ERDP    0x38

#define EVENT_TRANSFER 32
#define EVENT_COMMAND  33

xhci_t xhci_controllers[XHCI_MAX];
int xhci_count;

static uint32_t rd(volatile uint8_t* base, uint32_t reg) { return *(volatile uint32_t*)(base + reg); }
static void wr(volatile uint8_t* base, uint32_t reg, uint32_t v) { *(volatile uint32_t*)(base + reg) = v; }
static void wr64(volatile uint8_t* base, uint32_t reg, uint64_t v) { wr(base, reg, (uint32_t)v); wr(base, reg + 4, (uint32_t)(v >> 32)); }

volatile uint32_t* xhci_port(xhci_t* hc, int port) { return (volatile uint32_t*)(hc->op + R_PORTS + 16 * (port - 1)); }

/* ── Rings ──────────────────────────────────────────────────────────────── */

void ring_init(ring_t* r, void* page) {
    memset(page, 0, PAGE_SIZE);
    r->trb = page;
    r->next = 0;
    r->cycle = 1;
}

/* The controller takes a TRB once its cycle bit is right: that is written last. */
trb_t* ring_put(ring_t* r, uint64_t param, uint32_t status, uint32_t control) {
    trb_t* t = &r->trb[r->next++];
    t->param = param;
    t->status = status;
    __sync_synchronize();
    *(volatile uint32_t*)&t->control = control | r->cycle;
    if (r->next == RING_TRBS - 1) {
        trb_t* link = &r->trb[r->next];
        link->param = (uintptr_t)r->trb;
        __sync_synchronize();
        *(volatile uint32_t*)&link->control = TRB_TYPE(TRB_LINK) | 2 | r->cycle;   /* 2: the cycle changes */
        r->next = 0;
        r->cycle ^= 1;
    }
    return t;
}

/* ── Events ─────────────────────────────────────────────────────────────── */

static void transfer_event(xhci_t* hc, const trb_t* e) {
    uint32_t slot = e->control >> 24, dci = (e->control >> 16) & 31, code = e->status >> 24, left = e->status & 0xFFFFFF;
    usb_device_t* d = slot <= USB_SLOTS ? hc->slots[slot] : 0;
    usb_endpoint_t* ep = 0;
    for (int i = 0; d && i < USB_ENDPOINTS; i++) if (d->ep[i].dci && d->ep[i].dci == dci) ep = &d->ep[i];
    if (!ep) return;

    int good = code == CODE_SUCCESS || code == CODE_SHORT;
    if (!ep->input) {
        if (good && e->param != (uintptr_t)ep->last) return;
        ep->code = code;
        ep->left = left;
        ep->done = 1;
        return;
    }
    if (!good) { ep->halted = 1; return; }
    uint64_t at = (e->param - (uintptr_t)ep->ring.trb) / sizeof(trb_t);
    if (at >= RING_TRBS - 1) return;
    const trb_t* t = &ep->ring.trb[at];
    uint32_t size = t->status & 0x1FFFF;
    const uint8_t* data = (const uint8_t*)(uintptr_t)t->param;
    if (left <= size) ep->input(d, ep, data, (int)(size - left));
    ring_put(&ep->ring, (uintptr_t)data, size, TRB_TYPE(TRB_NORMAL) | TRB_EVENT | TRB_SHORT_EVENT);
    hc->doorbell[slot] = dci;
}

void xhci_poll(xhci_t* hc) {
    uint64_t flags = arch_irq_save();
    int any = 0;
    while (!hc->dead) {
        trb_t* e = &hc->events.trb[hc->events.next];
        if ((*(volatile uint32_t*)&e->control & 1) != hc->events.cycle) break;
        __sync_synchronize();
        uint32_t type = (e->control >> 10) & 63;
        if (type == EVENT_TRANSFER) transfer_event(hc, e);
        if (type == EVENT_COMMAND && e->param == (uintptr_t)hc->command) {
            hc->command_code = e->status >> 24;
            hc->command_slot = e->control >> 24;
            hc->command_done = 1;
        }
        if (++hc->events.next == RING_TRBS) { hc->events.next = 0; hc->events.cycle ^= 1; }
        any = 1;
    }
    if (any) wr64(hc->rt, R_ERDP, (uintptr_t)&hc->events.trb[hc->events.next] | 8);
    arch_irq_restore(flags);
}

int xhci_unplugged(xhci_t* hc, int port) {
    return (*xhci_port(hc, port) & (PORT_CONNECTED | PORT_C_CONNECT)) != PORT_CONNECTED;
}

/* The time comes from the timer's counter, as interrupts may be off: it runs down to 0 twice in a tick. */
int xhci_wait(xhci_t* hc, volatile int* flag, int ms, int port) {
    uint32_t last = arch_pit_count();
    for (int passes = 0; passes <= ms / (1000 / TIMER_HZ / 2) && !hc->dead; ) {
        xhci_poll(hc);
        if (*flag) return 0;
        if (port && xhci_unplugged(hc, port)) return -1;
        uint32_t now = arch_pit_count();
        if (now > last) passes++;
        last = now;
    }
    return -1;
}

int xhci_command(xhci_t* hc, uint64_t param, uint32_t control) {
    if (hc->dead) return -1;
    uint64_t flags = arch_irq_save();           /* a disk that recovers and the scan both give commands */
    hc->command_done = 0;
    hc->command = ring_put(&hc->commands, param, 0, control);
    hc->doorbell[0] = 0;
    int r = xhci_wait(hc, &hc->command_done, 5000, 0);
    if (r != 0) hc->dead = 1;                   /* the controller has to answer, whatever the device does */
    arch_irq_restore(flags);
    if (r == 0) return (int)hc->command_code;
    klog_error("USB: the controller does not answer");
    return -1;
}

/* ── Start ──────────────────────────────────────────────────────────────── */

static int wait_bits(volatile uint8_t* base, uint32_t reg, uint32_t mask, uint32_t value) {
    for (uint32_t start = timer_get_ticks(); timer_get_ticks() - start <= TIMER_HZ; )
        if ((rd(base, reg) & mask) == value) return 0;
    return -1;
}

/* The BIOS drives the controller for its own keyboard support until it is asked to stop. */
static void take_from_bios(volatile uint8_t* base, uint32_t offset) {
    for (int i = 0; i < 64 && offset && offset < MAP_SIZE - 8; i++) {
        uint32_t cap = rd(base, offset);
        if ((cap & 0xFF) == 1) {
            wr(base, offset, cap | 1u << 24);
            if (wait_bits(base, offset, 1u << 16, 0) != 0) wr(base, offset, (cap | 1u << 24) & ~(1u << 16));
            uint32_t control = rd(base, offset + 4);
            wr(base, offset + 4, (control & 0x000E1FEE) | 0xE0000000);      /* no more SMIs; clear those that wait */
            return;
        }
        uint32_t next = (cap >> 8) & 0xFF;
        offset = next ? offset + next * 4 : 0;
    }
}

/* Intel's chipsets of 2012-2014 give the ports to an older controller unless told otherwise. */
static void take_ports(const pci_device_t* dev) {
    static const uint16_t ids[] = { 0x1E31, 0x8C31, 0x9C31, 0x9CB1, 0x0F35 };
    if (dev->vendor_id != 0x8086) return;
    for (unsigned i = 0; i < sizeof ids / sizeof ids[0]; i++) {
        if (dev->device_id != ids[i]) continue;
        pci_config_write32(dev, 0xD8, pci_config_read32(dev->bus, dev->slot, dev->function, 0xDC));
        pci_config_write32(dev, 0xD0, pci_config_read32(dev->bus, dev->slot, dev->function, 0xD4));
    }
}

static int start(xhci_t* hc, const pci_device_t* dev, volatile uint8_t* base) {
    hc->op = base + (rd(base, 0) & 0xFF);
    uint32_t params1 = rd(base, 0x04), params2 = rd(base, 0x08), caps = rd(base, 0x10);
    uint32_t doorbells = rd(base, 0x14) & ~3u, runtime = rd(base, 0x18) & ~31u;
    hc->ports = params1 >> 24;
    if (rd(base, 0) == 0xFFFFFFFF || hc->ports > USB_ROOT_PORTS || doorbells > MAP_SIZE - 1024 || runtime > MAP_SIZE - 64) return -1;
    hc->rt = base + runtime;
    hc->doorbell = (volatile uint32_t*)(base + doorbells);
    hc->context = caps & 4 ? 64 : 32;

    take_from_bios(base, (caps >> 16) * 4);
    take_ports(dev);
    wr(hc->op, R_COMMAND, rd(hc->op, R_COMMAND) & ~CMD_RUN);
    if (wait_bits(hc->op, R_STATUS, STS_HALTED, STS_HALTED) != 0) return -1;
    wr(hc->op, R_COMMAND, CMD_RESET);
    timer_wait(2);                              /* some must be left alone for a moment */
    if (wait_bits(hc->op, R_COMMAND, CMD_RESET, 0) != 0 || wait_bits(hc->op, R_STATUS, STS_NOT_READY, 0) != 0) return -1;

    /* contexts, command ring, event ring, its table with the scratchpad's list after it */
    uint32_t pads = ((params2 >> 21) & 31) << 5 | params2 >> 27;
    if (pads > 256) return -1;
    uint64_t mem = pmm_alloc_pages(4 + pads);
    if (!mem) return -1;
    memset((void*)(uintptr_t)mem, 0, (4 + pads) * PAGE_SIZE);
    hc->contexts = (uint64_t*)(uintptr_t)mem;
    ring_init(&hc->commands, (void*)(uintptr_t)(mem + PAGE_SIZE));
    ring_init(&hc->events, (void*)(uintptr_t)(mem + 2 * PAGE_SIZE));
    uint64_t* table = (uint64_t*)(uintptr_t)(mem + 3 * PAGE_SIZE);
    table[0] = (uintptr_t)hc->events.trb;
    table[1] = RING_TRBS;
    for (uint32_t i = 0; i < pads; i++) table[8 + i] = mem + (4 + i) * PAGE_SIZE;
    if (pads) hc->contexts[0] = (uintptr_t)&table[8];

    uint32_t slots = params1 & 0xFF;
    wr(hc->op, R_CONFIG, slots < USB_SLOTS ? slots : USB_SLOTS);
    wr64(hc->op, R_DCBAAP, (uintptr_t)hc->contexts);
    wr64(hc->op, R_CRCR, (uintptr_t)hc->commands.trb | 1);
    wr(hc->rt, R_ERSTSZ, 1);
    wr64(hc->rt, R_ERDP, (uintptr_t)hc->events.trb);
    wr64(hc->rt, R_ERSTBA, (uintptr_t)table);
    wr(hc->op, R_COMMAND, CMD_RUN);
    if (wait_bits(hc->op, R_STATUS, STS_HALTED, 0) != 0) return -1;
    for (int p = 1; p <= hc->ports; p++) if (!(*xhci_port(hc, p) & PORT_POWER)) *xhci_port(hc, p) = PORT_POWER;
    return 0;
}

void xhci_find(void) {
    pci_device_t* devices;
    int n = pci_get_devices(&devices);
    for (int i = 0; i < n && xhci_count < XHCI_MAX; i++) {
        const pci_device_t* dev = &devices[i];
        if (dev->class_code != 0x0C || dev->subclass != 0x03 || dev->prog_if != 0x30) continue;
        uint64_t phys = dev->bar[0] & ~0xFull, virt = MAP_BASE + (uint64_t)xhci_count * MAP_SIZE;
        if ((dev->bar[0] & 6) == 4) phys |= (uint64_t)dev->bar[1] << 32;
        int mapped = phys != 0;
        for (uint64_t o = 0; mapped && o < MAP_SIZE; o += PAGE_SIZE)
            if (vmm_map_page_in(vmm_get_kernel_cr3(), virt + o, phys + o, PTE_WRITABLE | PTE_NOCACHE | PTE_WRITETHROUGH) != 0) mapped = 0;
        if (!mapped) continue;
        pci_enable_bus_master(dev);
        xhci_t* hc = &xhci_controllers[xhci_count];
        if (start(hc, dev, (volatile uint8_t*)(uintptr_t)virt) == 0) xhci_count++;
        else { memset(hc, 0, sizeof *hc); klog_warn("USB: a controller does not start"); }
    }
}
