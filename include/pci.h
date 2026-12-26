#ifndef PCI_H
#define PCI_H

#include <stdint.h>

#define PCI_MAX_DEVICES 64

typedef struct {
    uint8_t bus;
    uint8_t slot;
    uint8_t function;
    uint16_t vendor_id;
    uint16_t device_id;
    uint8_t class_code;
    uint8_t subclass;
    uint8_t prog_if;
    uint8_t revision;
    uint8_t interrupt_line;
    uint32_t bar[6];
    const char* driver;         /* who has it, or 0 */
} pci_device_t;

void pci_init(void);
uint32_t pci_config_read32(uint8_t bus, uint8_t slot, uint8_t function, uint8_t offset);
void pci_config_write32(const pci_device_t* dev, uint8_t offset, uint32_t value);
int pci_get_devices(pci_device_t** devices);

/* A driver: what it is for (class, subclass and programming interface, as far as mask says), and how it starts.
 * start: 0 if the device works and is this driver's from now on, -1 if it is not. */
typedef struct {
    const char* name;
    uint32_t kind, mask;
    int (*start)(const pci_device_t* dev);
} pci_driver_t;

/* Offers it the devices of its kind that nobody has, awake and able to do DMA. How many it took. */
int pci_start(const pci_driver_t* driver);
volatile uint8_t* pci_memory(const pci_device_t* dev, int bar, uint32_t at, uint32_t bytes);     /* a piece of one of its memories, or 0 */
volatile uint8_t* pci_registers(const pci_device_t* dev, uint32_t bytes);       /* the start of the first */
uint8_t pci_capability(const pci_device_t* dev, uint8_t id);    /* where it is in the configuration space, or 0 */

/* From now on handler() is called when the device interrupts: on the first processor, with interrupts off, and it must not wait.
 * It may process_wake_all(); one that sleeps urgently goes on at once then. Drivers that share a handler share its vector.
 * 0, or -1 if the device or the computer cannot (no MSI, no APIC): then the driver has to look for itself. */
int pci_interrupt(const pci_device_t* dev, void (*handler)(void));
void irq14_interrupt(void (*handler)(void));    /* the same for the old disk controller, which has a wire to the PIC */
void pci_interrupted(uint64_t n);               /* the n-th vector came: only for schedule_device() */

#endif
