/* One device: the controller's idea of it (contexts), its endpoints and its transfers */
#include "usb_internal.h"
#include "pmm.h"

#define CONTROL_MS 2000

static uint32_t* input_context(const usb_device_t* d, int n) { return (uint32_t*)(d->page + (uint32_t)n * d->hc->context); }
static uint32_t* output_context(const usb_device_t* d, int n) { return (uint32_t*)(d->page + PAGE_SIZE + (uint32_t)n * d->hc->context); }
static uint32_t slot_of(const usb_device_t* d) { return (uint32_t)d->slot << 24; }

/* The input context: which contexts it adds, then the slot's, then those of the endpoints. */
static uint32_t* begin_input(usb_device_t* d, uint32_t add) {
    memset(d->page, 0, PAGE_SIZE);
    input_context(d, 0)[1] = add;
    memcpy(input_context(d, 1), output_context(d, 0), 12);
    return input_context(d, 1);
}

static void put_endpoint(usb_device_t* d, const usb_endpoint_t* ep) {
    static const uint8_t out_types[] = { 4, 1, 2, 3 };          /* +4: in; control is always 4 */
    uint32_t* c = input_context(d, ep->dci + 1);
    uint32_t type = out_types[ep->type] + (ep->type && (ep->address & 0x80) ? 4 : 0);
    c[0] = (uint32_t)ep->interval << 16;
    c[1] = 3u << 1 | type << 3 | (uint32_t)ep->packet << 16;     /* 3 tries */
    uint64_t at = (uintptr_t)&ep->ring.trb[ep->ring.next] | ep->ring.cycle;
    c[2] = (uint32_t)at;
    c[3] = (uint32_t)(at >> 32);
    c[4] = ep->type == 3 ? (uint32_t)ep->packet << 16 | ep->packet : (ep->type ? 1024 : 8);
}

int device_address(usb_device_t* d) {
    uint64_t mem = dma_alloc(d->hc->pci, 4);
    if (!mem) return -1;
    d->page = (uint8_t*)(uintptr_t)mem;
    if (xhci_command(d->hc, 0, TRB_TYPE(TRB_ENABLE_SLOT)) != CODE_SUCCESS || !d->hc->command_slot || d->hc->command_slot > USB_SLOTS) return -1;
    d->slot = (uint8_t)d->hc->command_slot;
    d->ep[0].dci = 1;
    d->ep[0].packet = d->speed == SPEED_HIGH ? 64 : (d->speed >= SPEED_SUPER ? 512 : 8);
    ring_init(&d->ep[0].ring, d->page + 2 * PAGE_SIZE);
    d->hc->slots[d->slot] = d;
    d->hc->contexts[d->slot] = (uintptr_t)output_context(d, 0);

    uint32_t* s = begin_input(d, 3);
    s[0] = 1u << 27 | (uint32_t)d->speed << 20 | d->route;
    s[1] = (uint32_t)d->root_port << 16;
    s[2] = d->tt_slot | (uint32_t)d->tt_port << 8;
    put_endpoint(d, &d->ep[0]);
    return xhci_command(d->hc, (uintptr_t)d->page, TRB_TYPE(TRB_ADDRESS) | slot_of(d)) == CODE_SUCCESS ? 0 : -1;
}

int device_set_packet(usb_device_t* d, uint16_t packet) {
    d->ep[0].packet = packet;
    begin_input(d, 2);
    put_endpoint(d, &d->ep[0]);
    return xhci_command(d->hc, (uintptr_t)d->page, TRB_TYPE(TRB_EVALUATE) | slot_of(d)) == CODE_SUCCESS ? 0 : -1;
}

int device_add_endpoints(usb_device_t* d) {
    uint32_t add = 1, highest = 1;
    for (int i = 1; i < USB_ENDPOINTS; i++) {
        usb_endpoint_t* ep = &d->ep[i];
        if (!ep->dci) continue;
        ep->page = (uint8_t*)(uintptr_t)dma_alloc(d->hc->pci, 2);
        if (!ep->page) return -1;
        ring_init(&ep->ring, ep->page);
        add |= 1u << ep->dci;
        if (ep->dci > highest) highest = ep->dci;
    }
    uint32_t* s = begin_input(d, add);
    s[0] = (s[0] & ~(31u << 27)) | highest << 27;
    for (int i = 1; i < USB_ENDPOINTS; i++) if (d->ep[i].dci) put_endpoint(d, &d->ep[i]);
    return xhci_command(d->hc, (uintptr_t)d->page, TRB_TYPE(TRB_CONFIGURE) | slot_of(d)) == CODE_SUCCESS ? 0 : -1;
}

int device_make_hub(usb_device_t* d, int think_time) {
    uint32_t* s = begin_input(d, 1);
    s[0] |= 1u << 26;
    s[1] = (s[1] & 0x00FFFFFF) | (uint32_t)d->ports << 24;
    s[2] |= (uint32_t)think_time << 16;
    return xhci_command(d->hc, (uintptr_t)d->page, TRB_TYPE(TRB_CONFIGURE) | slot_of(d)) == CODE_SUCCESS ? 0 : -1;
}

/* The controller lets go of its memory first. If it does not answer, the memory stays taken. */
void device_free(usb_device_t* d) {
    int gone = !d->slot;
    if (d->slot) {
        gone = xhci_command(d->hc, 0, TRB_TYPE(TRB_DISABLE_SLOT) | slot_of(d)) >= 0;
        uint64_t flags = arch_irq_save();
        d->hc->slots[d->slot] = 0;
        if (gone) d->hc->contexts[d->slot] = 0;
        arch_irq_restore(flags);
    }
    for (int i = 1; gone && i < USB_ENDPOINTS; i++) if (d->ep[i].page) dma_free(d->hc->pci, (uintptr_t)d->ep[i].page, 2);
    if (gone && d->page) dma_free(d->hc->pci, (uintptr_t)d->page, 4);
    memset(d, 0, sizeof *d);
}

/* ── Transfers ──────────────────────────────────────────────────────────── */

/* Makes the controller's side of an endpoint work again, after an error or a transfer that took too long. */
static int restart(usb_device_t* d, usb_endpoint_t* ep) {
    uint32_t where = slot_of(d) | (uint32_t)ep->dci << 16, state = output_context(d, ep->dci)[0] & 7;
    if (state == 2) xhci_command(d->hc, 0, TRB_TYPE(TRB_RESET_EP) | where);
    if (state == 1) xhci_command(d->hc, 0, TRB_TYPE(TRB_STOP_EP) | where);
    uint64_t at = (uintptr_t)&ep->ring.trb[ep->ring.next] | ep->ring.cycle;
    return xhci_command(d->hc, at, TRB_TYPE(TRB_SET_DEQUEUE) | where) == CODE_SUCCESS ? 0 : -1;
}

/* Starts what is on the endpoint's ring, up to last, and waits for its end. */
static int run(usb_device_t* d, usb_endpoint_t* ep, const trb_t* last, int ms) {
    ep->last = last;
    ep->done = 0;
    d->hc->doorbell[d->slot] = ep->dci;
    int r = xhci_wait(d->hc, &ep->done, ms, d->root_port);
    if (r == 0 && (ep->code == CODE_SUCCESS || ep->code == CODE_SHORT)) return 0;
    if (r != 0) ep->code = 0;
    return -1;
}

int usb_control(usb_device_t* d, uint8_t type, uint8_t request, uint16_t value, uint16_t index, void* data, uint16_t len) {
    usb_endpoint_t* ep = &d->ep[0];
    uint8_t* bounce = d->page + 3 * PAGE_SIZE;
    int in = type & 0x80;
    if (len > PAGE_SIZE) return -1;
    if (in) memset(bounce, 0, len);
    else if (len) memcpy(bounce, data, len);
    uint64_t setup = type | (uint64_t)request << 8 | (uint64_t)value << 16 | (uint64_t)index << 32 | (uint64_t)len << 48;
    ring_put(&ep->ring, setup, 8, TRB_TYPE(TRB_SETUP) | TRB_IMMEDIATE | (len ? (in ? 3u : 2u) << 16 : 0));
    if (len) ring_put(&ep->ring, (uintptr_t)bounce, len, TRB_TYPE(TRB_DATA) | (in ? TRB_IN : 0));
    const trb_t* last = ring_put(&ep->ring, 0, 0, TRB_TYPE(TRB_STATUS) | TRB_EVENT | (len && in ? 0 : TRB_IN));
    if (run(d, ep, last, CONTROL_MS) != 0) { restart(d, ep); return -1; }
    if (in && len) memcpy(data, bounce, len);
    return 0;
}

int usb_bulk(usb_device_t* d, usb_endpoint_t* ep, void* data, uint32_t len, int ms) {
    uint8_t* bounce = ep->page + PAGE_SIZE;
    int in = ep->address & 0x80;
    uint32_t done = 0;
    while (done < len) {
        uint32_t n = len - done < PAGE_SIZE ? len - done : PAGE_SIZE;
        if (!in) memcpy(bounce, (uint8_t*)data + done, n);
        if (run(d, ep, ring_put(&ep->ring, (uintptr_t)bounce, n, TRB_TYPE(TRB_NORMAL) | TRB_EVENT | TRB_SHORT_EVENT), ms) != 0) return -1;
        uint32_t got = ep->left < n ? n - ep->left : 0;
        if (in) memcpy((uint8_t*)data + done, bounce, got);
        done += got;
        if (got < n) break;                     /* it has no more to say */
    }
    return (int)done;
}

int usb_unhalt(usb_device_t* d, usb_endpoint_t* ep) {
    int r = restart(d, ep);
    return usb_control(d, 0x02, 1, 0, ep->address, 0, 0) == 0 ? r : -1;     /* CLEAR_FEATURE(ENDPOINT_HALT) */
}

void usb_listen(usb_device_t* d, usb_endpoint_t* ep) {
    uint32_t size = ep->packet < USB_INPUT_SIZE ? ep->packet : USB_INPUT_SIZE;
    uint64_t flags = arch_irq_save();
    ep->halted = 0;
    for (int i = 0; i < USB_INPUT_BUFFERS; i++)
        ring_put(&ep->ring, (uintptr_t)(ep->page + PAGE_SIZE + i * USB_INPUT_SIZE), size, TRB_TYPE(TRB_NORMAL) | TRB_EVENT | TRB_SHORT_EVENT);
    d->hc->doorbell[d->slot] = ep->dci;
    arch_irq_restore(flags);
}
