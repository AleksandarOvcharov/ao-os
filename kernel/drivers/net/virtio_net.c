/* virtio-net over the legacy (transitional) PCI interface, as QEMU, KVM and
 * VirtualBox offer it: two virtqueues shared with the device in ordinary
 * memory. The kernel is identity mapped, so an address here is also the
 * physical address the device needs. */
#include "net_internal.h"
#include "nic.h"
#include "io.h"
#include "string.h"
#include "klog.h"
#include "iommu.h"

/* Registers in BAR0 (I/O space). */
#define R_DEVICE_FEATURES 0x00
#define R_GUEST_FEATURES  0x04
#define R_QUEUE_PFN       0x08
#define R_QUEUE_SIZE      0x0C
#define R_QUEUE_SELECT    0x0E
#define R_QUEUE_NOTIFY    0x10
#define R_STATUS          0x12
#define R_ISR             0x13
#define R_MAC             0x14

#define S_ACKNOWLEDGE 1
#define S_DRIVER      2
#define S_DRIVER_OK   4
#define S_FAILED      128

#define F_NET_MAC     (1u << 5)

#define DESC_NEXT     1
#define DESC_WRITE    2      /* device writes into this buffer */

#define QUEUE_MAX     256
#define QUEUE_BYTES   (4 * 4096)   /* enough for a 256-entry legacy queue */
#define RX_BUFFERS    32
#define FRAME_MAX     1600

typedef struct { uint64_t addr; uint32_t len; uint16_t flags, next; } __attribute__((packed)) desc_t;
typedef struct { uint16_t flags, idx, ring[]; } avail_t;
typedef struct { uint32_t id, len; } used_elem_t;
typedef struct { uint16_t flags, idx; used_elem_t ring[]; } used_t;

typedef struct {
    uint16_t size;
    desc_t* desc;
    avail_t* avail;
    volatile used_t* used;
    uint16_t seen;           /* used entries already handled */
} queue_t;

/* Precedes every frame; all zero means no offloads. */
typedef struct {
    uint8_t flags, gso_type;
    uint16_t hdr_len, gso_size, csum_start, csum_offset;
} __attribute__((packed)) net_hdr_t;

/* All that the device may reach: whole pages with nothing else in them. */
static struct {
    uint8_t rx_mem[QUEUE_BYTES], tx_mem[QUEUE_BYTES];
    net_hdr_t rx_hdr[RX_BUFFERS], tx_hdr;
    uint8_t rx_data[RX_BUFFERS][FRAME_MAX], tx_data[FRAME_MAX];
} __attribute__((aligned(4096))) dma;
static queue_t rxq, txq;
static uint16_t io;

static inline void barrier(void) { asm volatile("mfence" : : : "memory"); }

static int queue_setup(queue_t* q, uint16_t index, uint8_t* mem) {
    outw(io + R_QUEUE_SELECT, index);
    uint16_t size = inw(io + R_QUEUE_SIZE);
    if (size < 2 * RX_BUFFERS || size > QUEUE_MAX) return -1;
    memset(mem, 0, QUEUE_BYTES);
    /* Legacy layout: descriptors, available ring, then the used ring on the
     * next page boundary. */
    uint32_t avail_off = 16u * size;
    uint32_t used_off = (avail_off + 6 + 2u * size + 4095) & ~4095u;
    q->size = size;
    q->desc = (desc_t*)mem;
    q->avail = (avail_t*)(mem + avail_off);
    q->used = (volatile used_t*)(mem + used_off);
    q->seen = 0;
    outl(io + R_QUEUE_PFN, (uint32_t)((uintptr_t)mem >> 12));
    return 0;
}

/* A two-descriptor chain: virtio header, then the frame. */
static void set_chain(queue_t* q, uint16_t head, net_hdr_t* hdr, uint8_t* data, uint32_t len, uint16_t dir) {
    q->desc[head].addr = (uintptr_t)hdr;
    q->desc[head].len = sizeof(*hdr);
    q->desc[head].flags = DESC_NEXT | dir;
    q->desc[head].next = head + 1;
    q->desc[head + 1].addr = (uintptr_t)data;
    q->desc[head + 1].len = len;
    q->desc[head + 1].flags = dir;
}

/* Hands a chain to the device. */
static void offer(queue_t* q, uint16_t index, uint16_t head) {
    q->avail->ring[q->avail->idx % q->size] = head;
    barrier();
    q->avail->idx++;
    barrier();
    outw(io + R_QUEUE_NOTIFY, index);
}

static int vio_send(const uint8_t* frame, uint16_t len) {
    uint16_t out = len < 60 ? 60 : len;
    uint64_t fl = net_irq_save();
    /* One transmit buffer: wait until the device is done with the last frame. */
    for (uint32_t i = 0; i < 1000000 && txq.used->idx != txq.avail->idx; i++) asm volatile("pause");
    if (txq.used->idx != txq.avail->idx) { net_irq_restore(fl); return -1; }
    memcpy(dma.tx_data, frame, len);
    if (out > len) memset(dma.tx_data + len, 0, out - len);
    set_chain(&txq, 0, &dma.tx_hdr, dma.tx_data, out, 0);
    offer(&txq, 1, 0);
    net_status.packets_tx++;
    net_irq_restore(fl);
    return 0;
}

static int vio_receive(uint8_t* frame, uint16_t* len) {
    uint64_t fl = net_irq_save();
    if (rxq.seen == rxq.used->idx) { *len = 0; net_irq_restore(fl); return 0; }
    barrier();
    volatile used_elem_t* e = &rxq.used->ring[rxq.seen % rxq.size];
    uint32_t head = e->id, total = e->len;
    rxq.seen++;
    int result = -1;
    *len = 0;
    if (head < 2 * RX_BUFFERS && !(head & 1)) {
        if (total > sizeof(net_hdr_t) && total - sizeof(net_hdr_t) <= FRAME_MAX) {
            *len = (uint16_t)(total - sizeof(net_hdr_t));
            memcpy(frame, dma.rx_data[head / 2], *len);
            net_status.packets_rx++;
            result = 1;
        }
        offer(&rxq, 0, (uint16_t)head);     /* give the buffer back */
    }
    if (result != 1) net_status.rx_errors++;
    net_irq_restore(fl);
    return result;
}

static void vio_irq(void) {
    if (!(inb(io + R_ISR) & 1)) return;     /* reading also acknowledges */
    net_status.irq_count++;
    net_poll();
}

static const nic_ops_t ops = { vio_send, vio_receive, vio_irq };

const nic_ops_t* virtio_net_attach(const pci_device_t* dev) {
    if (dev->vendor_id != 0x1AF4 || dev->device_id != 0x1000) return 0;
    if (!(dev->bar[0] & 1)) return 0;       /* modern-only device: not supported */
    io = (uint16_t)(dev->bar[0] & ~0x3u);
    if (iommu_allow(dev, (uintptr_t)&dma, sizeof dma) != 0) return 0;
    pci_enable_bus_master(dev);

    outb(io + R_STATUS, 0);                 /* reset */
    outb(io + R_STATUS, S_ACKNOWLEDGE);
    outb(io + R_STATUS, S_ACKNOWLEDGE | S_DRIVER);
    uint32_t features = inl(io + R_DEVICE_FEATURES);
    outl(io + R_GUEST_FEATURES, features & F_NET_MAC);

    if (queue_setup(&rxq, 0, dma.rx_mem) != 0 || queue_setup(&txq, 1, dma.tx_mem) != 0) {
        outb(io + R_STATUS, S_FAILED);
        klog_warn("virtio-net: unsupported queue size");
        return 0;
    }
    if (features & F_NET_MAC)
        for (int i = 0; i < 6; i++) net_status.mac[i] = inb(io + R_MAC + i);

    txq.avail->flags = 1;                   /* no interrupt after each transmit */
    outb(io + R_STATUS, S_ACKNOWLEDGE | S_DRIVER | S_DRIVER_OK);
    for (uint16_t i = 0; i < RX_BUFFERS; i++) {
        set_chain(&rxq, (uint16_t)(2 * i), &dma.rx_hdr[i], dma.rx_data[i], FRAME_MAX, DESC_WRITE);
        offer(&rxq, 0, (uint16_t)(2 * i));
    }
    net_status.driver = NET_DRIVER_VIRTIO;
    net_status.io_base = io;
    return &ops;
}
