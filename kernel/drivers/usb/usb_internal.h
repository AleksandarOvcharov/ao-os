#ifndef USB_INTERNAL_H
#define USB_INTERNAL_H

/* Private to kernel/drivers/usb/.
 *
 *   xhci.c     the controller: its rings, commands and events
 *   device.c   one device: its endpoints and transfers
 *   usb.c      finding, setting up and removing devices
 *   hub.c      hubs
 *   hid.c      keyboards and mice
 *   storage.c  sticks and disks
 *
 * Memory is identity mapped, so an address here is also the one the controller needs.
 * Commands and the scan for devices belong to one process; transfers of a disk may come
 * from any. Events are taken with interrupts off, by the timer or by whoever waits. */

#include "usb.h"
#include "entropy.h"
#include "string.h"
#include "iommu.h"

#define USB_DEVICES 16
#define USB_SLOTS 32
#define USB_ENDPOINTS 5             /* of a device, with the control endpoint */
#define USB_ROOT_PORTS 64
#define USB_INPUT_BUFFERS 16        /* what an endpoint may say between two ticks */
#define USB_INPUT_SIZE 64

enum { SPEED_FULL = 1, SPEED_LOW, SPEED_HIGH, SPEED_SUPER };

/* A transfer request block, and a ring of them (one page; the last one leads back to the first). */
typedef struct { uint64_t param; uint32_t status, control; } trb_t;
#define RING_TRBS 256
typedef struct { trb_t* trb; uint32_t next, cycle; } ring_t;

#define TRB_NORMAL      1
#define TRB_SETUP       2
#define TRB_DATA        3
#define TRB_STATUS      4
#define TRB_LINK        6
#define TRB_ENABLE_SLOT 9
#define TRB_DISABLE_SLOT 10
#define TRB_ADDRESS     11
#define TRB_CONFIGURE   12
#define TRB_EVALUATE    13
#define TRB_RESET_EP    14
#define TRB_STOP_EP     15
#define TRB_SET_DEQUEUE 16
#define TRB_TYPE(t)     ((uint32_t)(t) << 10)
#define TRB_SHORT_EVENT (1u << 2)
#define TRB_EVENT       (1u << 5)
#define TRB_IMMEDIATE   (1u << 6)
#define TRB_IN          (1u << 16)

#define CODE_SUCCESS 1
#define CODE_STALL   6
#define CODE_SHORT   13

struct usb_device;

typedef struct usb_endpoint {
    ring_t ring;
    uint8_t dci;                    /* its number for the controller; 0: not used */
    uint8_t address;                /* in the device; 0x80: in */
    uint16_t packet;
    uint8_t interval;               /* interrupt endpoints: 2^n * 125 us */
    uint8_t type;                   /* 0 control, 2 bulk, 3 interrupt */
    uint8_t interface, kind;
    volatile int done;              /* the last transfer is over: */
    uint32_t code, left;            /*   how, and the bytes that did not come */
    const trb_t* last;
    volatile int halted;            /* interrupt endpoints: the scan has to start it again */
    void (*input)(struct usb_device*, struct usb_endpoint*, const uint8_t* data, int len);
    uint8_t held[8];                /* hid.c: the last report */
    uint8_t* page;                  /* the ring, then a page for the data */
} usb_endpoint_t;

enum { KIND_OTHER, KIND_KEYBOARD, KIND_MOUSE, KIND_DISK, KIND_HUB };

typedef struct usb_device {
    struct xhci* hc;                /* 0: this entry is free */
    struct usb_device* parent;      /* the hub, or 0 */
    uint8_t port, root_port;        /* of the hub or the controller; the controller's port under it all */
    uint8_t speed, depth, slot;
    uint8_t tt_slot, tt_port;       /* the fast hub that translates for a slow device */
    uint32_t route;
    uint16_t vendor, product;
    uint8_t* page;                  /* input context, output context, ring of ep[0], data */
    uint8_t ports;                  /* a hub's */
    uint32_t failed;                /* a hub's ports with something that does not work, one bit each */
    usb_endpoint_t ep[USB_ENDPOINTS];       /* ep[0]: control */
} usb_device_t;

typedef struct xhci {
    const pci_device_t* pci;
    volatile uint8_t *op, *rt;
    volatile uint32_t* doorbell;
    uint32_t context;               /* bytes in one context: 32 or 64 */
    int ports;
    volatile int dead;
    ring_t commands, events;
    uint64_t* contexts;             /* the output context of each slot */
    usb_device_t* slots[USB_SLOTS + 1];
    const trb_t* command;           /* the one that runs: */
    volatile int command_done;
    uint32_t command_code, command_slot;
    uint8_t failed[USB_ROOT_PORTS + 1];
} xhci_t;

/* xhci.c */
#define XHCI_MAX 4
extern xhci_t xhci_controllers[XHCI_MAX];
extern int xhci_count;
void xhci_find(void);
void xhci_poll(xhci_t* hc);
/* 0 when *flag is set. -1: it takes too long or, if port is not 0, what was in that port has been pulled out. */
int xhci_wait(xhci_t* hc, volatile int* flag, int ms, int port);
int xhci_unplugged(xhci_t* hc, int port);                       /* since the scan looked last */
int xhci_command(xhci_t* hc, uint64_t param, uint32_t control); /* the code it ends with, or -1 */
void ring_init(ring_t* r, void* page);
trb_t* ring_put(ring_t* r, uint64_t param, uint32_t status, uint32_t control);
volatile uint32_t* xhci_port(xhci_t* hc, int port);             /* PORTSC of port 1.. */

/* device.c */
int device_address(usb_device_t* d);
int device_set_packet(usb_device_t* d, uint16_t packet);        /* of the control endpoint */
int device_add_endpoints(usb_device_t* d);                      /* those in d->ep that have a dci */
int device_make_hub(usb_device_t* d, int think_time);
void device_free(usb_device_t* d);
/* A control transfer of at most 4096 bytes. 0 or -1. */
int usb_control(usb_device_t* d, uint8_t type, uint8_t request, uint16_t value, uint16_t index, void* data, uint16_t len);
int usb_bulk(usb_device_t* d, usb_endpoint_t* ep, void* data, uint32_t len, int ms);    /* bytes, or -1 */
int usb_unhalt(usb_device_t* d, usb_endpoint_t* ep);
void usb_listen(usb_device_t* d, usb_endpoint_t* ep);           /* hands what comes to ep->input */

/* usb.c */
void usb_sleep(uint32_t ticks);
usb_device_t* usb_child(const usb_device_t* hub, int port);
int usb_attach(xhci_t* hc, usb_device_t* hub, int port, int speed);
void usb_detach(usb_device_t* d);
extern usb_device_t usb_devices[USB_DEVICES];

/* hub.c */
int hub_attach(usb_device_t* d);
void hub_scan(usb_device_t* d);

/* hid.c */
int hid_attach(usb_device_t* d, usb_endpoint_t* ep);
void hid_detach(usb_device_t* d);
void hid_tick(void);

/* storage.c */
int storage_attach(usb_device_t* d);
void storage_detach(usb_device_t* d);

#endif
