/* The one active network card: picks a driver and forwards to it. */
#include "net_internal.h"
#include "nic.h"
#include "idt.h"
#include "entropy.h"

static const nic_ops_t* nic;

int nic_attach(const pci_device_t* dev) {
    nic = ne2k_attach(dev);
    if (!nic) nic = virtio_net_attach(dev);
    if (!nic) return -1;
    /* Only these two lines have handlers; on any other the stack just polls. */
    if (net_status.irq == 10 || net_status.irq == 11) idt_unmask_irq(net_status.irq);
    return 0;
}

int nic_ready(void) { return nic != 0; }

void nic_irq(void) {
    entropy_event(ENTROPY_NETWORK);
    if (nic) nic->irq();
}

int net_send_packet(const uint8_t* data, uint16_t len) {
    if (!nic || !data || len == 0 || len > NET_MAX_FRAME) return -1;
    return nic->send(data, len);
}

int net_receive_packet(uint8_t* data, uint16_t* len) {
    if (!nic || !data || !len) return -1;
    return nic->receive(data, len);
}
