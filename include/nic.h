#ifndef NIC_H
#define NIC_H

/* What the network stack needs from a network card driver. */

#include <stdint.h>
#include "pci.h"

typedef struct {
    int  (*send)(const uint8_t* frame, uint16_t len);      /* 0 ok, -1 error */
    /* 1 = a frame was copied out (at most 1600 bytes), 0 = none, -1 = bad. */
    int  (*receive)(uint8_t* frame, uint16_t* len);
    void (*irq)(void);                                     /* acknowledge + poll */
} nic_ops_t;

/* Probe and initialise dev; NULL if it is not this driver's card. Fills in
 * net_status (driver, io_base, mac). */
const nic_ops_t* ne2k_attach(const pci_device_t* dev);
const nic_ops_t* virtio_net_attach(const pci_device_t* dev);

/* drivers/net/nic.c */
int  nic_attach(const pci_device_t* dev);   /* 0 if some driver took it */
int  nic_ready(void);
void nic_irq(void);

#endif
