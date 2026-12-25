/* NE2000 (RTL8029 / QEMU ne2k_pci) driver: frame TX/RX and IRQ handling.
 *
 * All register sequences that select a register page or program the remote
 * DMA engine run with interrupts disabled. The IRQ handler and the polling
 * loops both touch this chip, and an interrupt landing between "select page 1"
 * and "select page 0" would otherwise read/write the wrong registers. */
#include "net_internal.h"
#include "io.h"
#include "string.h"
#include "klog.h"
#include "nic.h"

#define NE_CR     0x00
#define NE_PSTART 0x01
#define NE_PSTOP  0x02
#define NE_BNRY   0x03
#define NE_TPSR   0x04
#define NE_TBCR0  0x05
#define NE_ISR    0x07
#define NE_RSAR0  0x08
#define NE_RBCR0  0x0A
#define NE_RCR    0x0C
#define NE_TCR    0x0D
#define NE_DCR    0x0E
#define NE_IMR    0x0F
#define NE_DATA   0x10
#define NE_CURR   0x07

#define NE_TX_PAGE    0x40
#define NE_RX_START   0x46
#define NE_RX_SMALL   0x80      /* the end with 16 KB of memory */
#define NE_RX_LARGE   0xC0      /* and with 32 KB, as QEMU has */

static uint8_t rx_boundary, rx_stop;
static uint8_t tx_frame[1536];

static void ne2k_read_prom_mac(uint16_t io) {
    uint8_t prom[32];
    outb(io + NE_CR, 0x21);
    outb(io + NE_DCR, 0x49);
    outb(io + NE_RBCR0, 32);
    outb(io + NE_RBCR0 + 1, 0);
    outb(io + NE_RSAR0, 0);
    outb(io + NE_RSAR0 + 1, 0);
    outb(io + NE_CR, 0x0A);
    insw(io + NE_DATA, prom, 16);
    /* In word mode each PROM byte is doubled; the MAC is every other byte. */
    uint8_t mac[6];
    int nonzero = 0, allff = 1;
    for (int i = 0; i < 6; i++) {
        mac[i] = prom[i * 2];
        if (mac[i]) nonzero = 1;
        if (mac[i] != 0xFF) allff = 0;
    }
    if (nonzero && !allff) memcpy(net_status.mac, mac, 6);
}

static void remote(uint16_t io, uint16_t addr, uint8_t command) {
    outb(io + NE_RBCR0, 2);
    outb(io + NE_RBCR0 + 1, 0);
    outb(io + NE_RSAR0, (uint8_t)addr);
    outb(io + NE_RSAR0 + 1, (uint8_t)(addr >> 8));
    outb(io + NE_CR, command);
}

/* Is there memory of its own above the first 16 KB? The lower half is written last: it may show up there again.
 * Several connections that answer at once fill the small one, and what does not fit is lost. */
static int ne2k_large(uint16_t io) {
    static const uint16_t at[] = { 0x8000, 0xBFFE, 0x4000, 0x7FFE };
    uint16_t word;
    outb(io + NE_CR, 0x22);
    for (int i = 0; i < 4; i++) {
        word = i < 2 ? 0xA55A : 0x1234;
        remote(io, at[i], 0x12);
        outsw(io + NE_DATA, &word, 1);
    }
    for (int i = 0; i < 2; i++) {
        remote(io, at[i], 0x0A);
        insw(io + NE_DATA, &word, 1);
        if (word != 0xA55A) return 0;
    }
    return 1;
}

static void ne2k_setup(uint16_t io) {
    outb(io + NE_CR, 0x21);
    outb(io + NE_DCR, 0x49);
    outb(io + NE_RBCR0, 0);
    outb(io + NE_RBCR0 + 1, 0);
    outb(io + NE_RCR, 0x20);
    outb(io + NE_TCR, 0x02);
    rx_boundary = NE_RX_START;
    outb(io + NE_PSTART, NE_RX_START);
    outb(io + NE_PSTOP, rx_stop);
    outb(io + NE_BNRY, rx_boundary);
    outb(io + NE_ISR, 0xFF);
    outb(io + NE_IMR, 0x1F);
    outb(io + NE_CR, 0x61);
    outb(io + NE_CURR, NE_RX_START + 1);
    for (int i = 0; i < 6; i++) outb(io + 0x01 + i, net_status.mac[i]);
    for (int i = 0; i < 8; i++) outb(io + 0x08 + i, 0xFF);    /* every multicast group */
    outb(io + NE_CR, 0x22);
    outb(io + NE_TCR, 0x00);
    outb(io + NE_RCR, 0x0C);   /* accept unicast + broadcast + multicast (IPv6) */
}

/* Receive ring overflowed: drop everything in the ring and restart it. */
static void ne2k_recover(uint16_t io) {
    outb(io + NE_CR, 0x21);
    outb(io + NE_RBCR0, 0);
    outb(io + NE_RBCR0 + 1, 0);
    io_wait();
    outb(io + NE_TCR, 0x02);
    outb(io + NE_CR, 0x22);
    rx_boundary = NE_RX_START;
    outb(io + NE_BNRY, rx_boundary);
    outb(io + NE_CR, 0x62);
    outb(io + NE_CURR, NE_RX_START + 1);
    outb(io + NE_CR, 0x22);
    outb(io + NE_TCR, 0x00);
    outb(io + NE_ISR, 0xFF);
}

static int ne2k_send(const uint8_t* data, uint16_t len) {
    uint16_t io = (uint16_t)net_status.io_base;
    uint16_t out_len = len < 60 ? 60 : len;

    uint64_t fl = net_irq_save();
    memcpy(tx_frame, data, len);
    if (out_len > len) memset(tx_frame + len, 0, out_len - len);

    /* Wait for any previous transmit to leave the TX buffer (TXP clears). */
    for (uint32_t i = 0; i < 200000 && (inb(io + NE_CR) & 0x04); i++) { }

    outb(io + NE_ISR, 0x40);
    outb(io + NE_RBCR0, (uint8_t)(out_len & 0xFF));
    outb(io + NE_RBCR0 + 1, (uint8_t)(out_len >> 8));
    outb(io + NE_RSAR0, 0x00);
    outb(io + NE_RSAR0 + 1, NE_TX_PAGE);
    outb(io + NE_CR, 0x12);
    outsw(io + NE_DATA, tx_frame, (out_len + 1) / 2);
    outb(io + NE_TPSR, NE_TX_PAGE);
    outb(io + NE_TBCR0, (uint8_t)(out_len & 0xFF));
    outb(io + NE_TBCR0 + 1, (uint8_t)(out_len >> 8));
    outb(io + NE_CR, 0x26);
    net_status.packets_tx++;
    net_irq_restore(fl);
    return 0;
}

static int ne2k_receive(uint8_t* data, uint16_t* len) {
    uint16_t io = (uint16_t)net_status.io_base;
    int result;

    uint64_t fl = net_irq_save();

    outb(io + NE_CR, 0x62);
    uint8_t curr = inb(io + NE_CURR);
    outb(io + NE_CR, 0x22);

    uint8_t packet_page = (uint8_t)(rx_boundary + 1);
    if (packet_page >= rx_stop) packet_page = NE_RX_START;
    if (packet_page == curr) { *len = 0; net_irq_restore(fl); return 0; }

    uint8_t hdr[4];
    uint16_t addr = (uint16_t)packet_page << 8;
    outb(io + NE_RBCR0, 4);
    outb(io + NE_RBCR0 + 1, 0);
    outb(io + NE_RSAR0, (uint8_t)(addr & 0xFF));
    outb(io + NE_RSAR0 + 1, (uint8_t)(addr >> 8));
    outb(io + NE_CR, 0x0A);
    insw(io + NE_DATA, hdr, 2);

    uint8_t next_page = hdr[1];
    uint16_t count = (uint16_t)hdr[2] | ((uint16_t)hdr[3] << 8);
    if (next_page < NE_RX_START || next_page >= rx_stop || count < 4 || count > 1600) {
        net_status.rx_errors++;
        rx_boundary = curr == NE_RX_START ? (rx_stop - 1) : (uint8_t)(curr - 1);
        outb(io + NE_BNRY, rx_boundary);
        *len = 0;
        net_irq_restore(fl);
        return -1;
    }

    uint16_t payload_len = count - 4;
    uint16_t first = (uint16_t)((rx_stop - packet_page) << 8);
    if (first > count) first = count;
    uint16_t first_payload = first > 4 ? (uint16_t)(first - 4) : 0;
    if (first_payload > payload_len) first_payload = payload_len;

    outb(io + NE_RBCR0, (uint8_t)(first_payload & 0xFF));
    outb(io + NE_RBCR0 + 1, (uint8_t)(first_payload >> 8));
    outb(io + NE_RSAR0, (uint8_t)((addr + 4) & 0xFF));
    outb(io + NE_RSAR0 + 1, (uint8_t)((addr + 4) >> 8));
    outb(io + NE_CR, 0x0A);
    insw(io + NE_DATA, data, (first_payload + 1) / 2);

    if (first_payload < payload_len) {
        uint16_t rest = payload_len - first_payload;
        outb(io + NE_RBCR0, (uint8_t)(rest & 0xFF));
        outb(io + NE_RBCR0 + 1, (uint8_t)(rest >> 8));
        outb(io + NE_RSAR0, 0);
        outb(io + NE_RSAR0 + 1, NE_RX_START);
        outb(io + NE_CR, 0x0A);
        insw(io + NE_DATA, data + first_payload, (rest + 1) / 2);
    }

    rx_boundary = next_page == NE_RX_START ? (rx_stop - 1) : (uint8_t)(next_page - 1);
    outb(io + NE_BNRY, rx_boundary);
    outb(io + NE_ISR, 0x01);
    *len = payload_len;
    net_status.packets_rx++;
    result = 1;
    net_irq_restore(fl);
    return result;
}

static void ne2k_irq(void) {
    uint16_t io = (uint16_t)net_status.io_base;
    uint8_t isr = inb(io + NE_ISR);
    if (!isr) return;
    outb(io + NE_ISR, isr);
    net_status.irq_count++;
    if (isr & 0x10) {              /* ring overflow */
        net_status.rx_errors++;
        ne2k_recover(io);
        return;
    }
    if (isr & 0x05) net_poll();    /* RX ok / RX error */
}

static const nic_ops_t ops = { ne2k_send, ne2k_receive, ne2k_irq };

const nic_ops_t* ne2k_attach(const pci_device_t* dev) {
    if (dev->vendor_id != 0x10EC || dev->device_id != 0x8029) return 0;
    net_status.driver = NET_DRIVER_NE2000;
    net_status.io_base = dev->bar[0] & ~0x3U;
    uint16_t io = (uint16_t)net_status.io_base;
    ne2k_read_prom_mac(io);
    rx_stop = ne2k_large(io) ? NE_RX_LARGE : NE_RX_SMALL;
    ne2k_setup(io);
    return &ops;
}
