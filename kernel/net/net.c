/* Network stack core: initialisation, RX polling/dispatch, status reporting.
 * The protocol work lives in the sibling files (see net_internal.h). */
#include "net_internal.h"
#include "string.h"
#include "klog.h"

net_status_t net_status;
net_config_t net_cfg;

/* QEMU user-mode networking defaults, used when no DHCP server answers. */
#define FALLBACK_IP      0x0A00020FU   /* 10.0.2.15 */
#define FALLBACK_MASK    0xFFFFFF00U
#define FALLBACK_GATEWAY 0x0A000202U   /* 10.0.2.2  */
#define FALLBACK_DNS     0x0A000203U   /* 10.0.2.3  */

static volatile int poll_active;

const char* net_driver_name(net_driver_t driver) {
    switch (driver) {
        case NET_DRIVER_NE2000: return "NE2000";
        case NET_DRIVER_VIRTIO: return "virtio-net";
        default: return "none";
    }
}

static int is_virtio_net(uint16_t vendor, uint16_t device) {
    return vendor == 0x1AF4 && device >= 0x1000 && device <= 0x104F;
}

const net_status_t* net_get_status(void) { return &net_status; }
const net_config_t* net_get_config(void) { return &net_cfg; }
int net_in_poll(void) { return poll_active; }

static void apply_fallback(void) {
    net_cfg.ip = FALLBACK_IP;
    net_cfg.mask = FALLBACK_MASK;
    net_cfg.gateway = FALLBACK_GATEWAY;
    net_cfg.dns = FALLBACK_DNS;
    net_cfg.dhcp = 0;
    net_cfg.configured = 1;
}

void net_init(void) {
    memset(&net_status, 0, sizeof(net_status));
    memset(&net_cfg, 0, sizeof(net_cfg));
    net_status.initialized = 1;
    net_status.driver = NET_DRIVER_NONE;
    net_status.mac[0] = 0x52; net_status.mac[1] = 0x54; net_status.mac[2] = 0x00;
    net_status.mac[3] = 0x12; net_status.mac[4] = 0x34; net_status.mac[5] = 0x56;

    pci_device_t* devices = 0;
    int count = pci_get_devices(&devices);
    for (int i = 0; i < count; i++) {
        if (devices[i].class_code != 0x02 || devices[i].subclass != 0x00) continue;

        net_status.vendor_id = devices[i].vendor_id;
        net_status.device_id = devices[i].device_id;
        net_status.bus = devices[i].bus;
        net_status.slot = devices[i].slot;
        net_status.function = devices[i].function;
        net_status.irq = devices[i].interrupt_line;

        if (ne2k_attach(&devices[i]) == 0) {
            klog_info("Network device initialized: NE2000");
            klog_info("Requesting IP configuration via DHCP...");
            if (net_dhcp_start() == 1) {
                klog_info("DHCP lease acquired");
            } else {
                klog_warn("No DHCP answer - using 10.0.2.15/24 defaults");
                apply_fallback();
            }
            return;
        }
        if (is_virtio_net(devices[i].vendor_id, devices[i].device_id)) {
            net_status.driver = NET_DRIVER_VIRTIO;
            net_status.io_base = devices[i].bar[0] & ~0x3U;
            klog_warn("Network device detected: virtio-net (no driver yet)");
            return;
        }
    }

    klog_warn("No supported network device detected");
}

int net_arp_init(void)  { return net_status.driver != NET_DRIVER_NONE ? 0 : -1; }
int net_ipv4_init(void) { return net_status.driver != NET_DRIVER_NONE ? 0 : -1; }
int net_icmp_init(void) { return net_status.driver != NET_DRIVER_NONE ? 0 : -1; }
int net_udp_init(void)  { return net_status.driver != NET_DRIVER_NONE ? 0 : -1; }
int net_tcp_init(void)  { return net_status.driver != NET_DRIVER_NONE ? 0 : -1; }

void net_irq_handler(uint64_t irq) {
    if (net_status.driver != NET_DRIVER_NE2000 || irq != net_status.irq || !net_status.io_base) return;
    ne2k_irq();
}

/* Drains the NIC and dispatches frames. Not reentrant: the IRQ handler and
 * every blocking wait loop call this, so a nested call just returns. */
int net_poll(void) {
    static uint8_t frame[1600];
    if (net_status.driver != NET_DRIVER_NE2000) return 0;

    uint64_t fl = net_irq_save();
    if (poll_active) { net_irq_restore(fl); return 0; }
    poll_active = 1;
    net_irq_restore(fl);

    int handled = 0;
    for (int i = 0; i < 32; i++) {
        uint16_t len = 0;
        int r = net_receive_packet(frame, &len);
        if (r <= 0 || len < 14) break;
        uint16_t type = net_bswap16(*(uint16_t*)(frame + 12));
        if (type == ETH_TYPE_ARP) arp_input(frame, len);
        else if (type == ETH_TYPE_IPV4) ip_input(frame, len);
        else net_status.dropped++;
        handled++;
    }
    poll_active = 0;
    return handled;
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
