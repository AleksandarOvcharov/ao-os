/* Network stack core: initialisation, RX polling/dispatch, status reporting.
 * The protocol work lives in the sibling files (see net_internal.h). */
#include "net_internal.h"
#include "string.h"
#include "klog.h"
#include "nic.h"

net_status_t net_status;
net_config_t net_cfg;
net_config6_t net_cfg6;

static volatile int poll_active;

const char* net_driver_name(net_driver_t driver) {
    switch (driver) {
        case NET_DRIVER_NE2000: return "NE2000";
        case NET_DRIVER_VIRTIO: return "virtio-net";
        default: return "none";
    }
}

const net_status_t* net_get_status(void) { return &net_status; }
const net_config_t* net_get_config(void) { return &net_cfg; }
const net_config6_t* net_get_config6(void) { return &net_cfg6; }

static int attach(const pci_device_t* dev);
static pci_driver_t driver = { "net", 0x020000, 0xFFFF00, attach };

static int attach(const pci_device_t* dev) {
    if (nic_ready()) return -1;
    net_status.vendor_id = dev->vendor_id;
    net_status.device_id = dev->device_id;
    net_status.bus = dev->bus;
    net_status.slot = dev->slot;
    net_status.function = dev->function;
    net_status.irq = dev->interrupt_line;
    if (nic_attach(dev) != 0) return -1;
    driver.name = net_driver_name(net_status.driver);
    return 0;
}

void net_init(void) {
    memset(&net_status, 0, sizeof(net_status));
    memset(&net_cfg, 0, sizeof(net_cfg));
    memset(&net_cfg6, 0, sizeof(net_cfg6));
    net_status.initialized = 1;
    net_status.driver = NET_DRIVER_NONE;
    net_status.mac[0] = 0x52; net_status.mac[1] = 0x54; net_status.mac[2] = 0x00;
    net_status.mac[3] = 0x12; net_status.mac[4] = 0x34; net_status.mac[5] = 0x56;

    if (!pci_start(&driver)) klog_warn("No supported network device detected");
    else klog_info(net_status.driver == NET_DRIVER_NE2000 ? "Network device initialized: NE2000" : "Network device initialized: virtio-net");
}

void net_irq_handler(uint64_t irq) {
    if (irq != net_status.irq) return;
    uint64_t fl = net_lock();
    nic_irq();
    net_unlock(fl);
}

/* Drains the NIC and dispatches frames. Not reentrant: the IRQ handler and
 * every blocking wait loop call this, so a nested call just returns; and one
 * on another processor too, whose frames are taken already. */
int net_poll(void) {
    static uint8_t frame[1600];
    if (net_status.driver == NET_DRIVER_NONE || poll_active) return 0;

    uint64_t fl = net_lock();
    if (poll_active) { net_unlock(fl); return 0; }
    poll_active = 1;

    int handled = 0;
    for (int i = 0; i < 32; i++) {
        uint16_t len = 0;
        int r = net_receive_packet(frame, &len);
        if (r <= 0 || len < 14) break;
        uint16_t type = net_bswap16(*(uint16_t*)(frame + 12));
        if (type == ETH_TYPE_ARP) arp_input(frame, len);
        else if (type == ETH_TYPE_IPV4) ip_input(frame, len);
        else if (type == ETH_TYPE_IPV6) ip6_input(frame, len);
        else net_status.dropped++;
        handled++;
    }
    poll_active = 0;
    net_unlock(fl);
    return handled;
}

/* Timer interrupt, TIMER_HZ times a second. Must never block. */
void net_tick(void) {
    uint64_t fl = net_lock();
    const char* news = dhcp_tick();
    ip6_tick();
    tcp_tick();
    net_unlock(fl);
    if (news) klog_warn(news);
}

int net_format_device_stats(char* buffer, uint32_t* size, uint32_t max_size) {
    if (!buffer || !size || max_size == 0) return -1;
    uint32_t pos = 0;
    net_append_str(buffer, &pos, max_size, "iface driver rx tx irq rxerr drop csum mac\n");
    net_append_str(buffer, &pos, max_size, "eth0 ");
    net_append_str(buffer, &pos, max_size, net_driver_name(net_status.driver));
    net_append_str(buffer, &pos, max_size, " ");
    net_append_u32(buffer, &pos, max_size, net_status.packets_rx);
    net_append_str(buffer, &pos, max_size, " ");
    net_append_u32(buffer, &pos, max_size, net_status.packets_tx);
    net_append_str(buffer, &pos, max_size, " ");
    net_append_u32(buffer, &pos, max_size, net_status.irq_count);
    net_append_str(buffer, &pos, max_size, " ");
    net_append_u32(buffer, &pos, max_size, net_status.rx_errors);
    net_append_str(buffer, &pos, max_size, " ");
    net_append_u32(buffer, &pos, max_size, net_status.dropped);
    net_append_str(buffer, &pos, max_size, " ");
    net_append_u32(buffer, &pos, max_size, net_status.checksum_errors);
    net_append_str(buffer, &pos, max_size, " ");
    net_append_mac(buffer, &pos, max_size, net_status.mac);
    net_append_str(buffer, &pos, max_size, "\n");
    buffer[pos < max_size ? pos : max_size - 1] = '\0';
    *size = pos;
    return 0;
}
