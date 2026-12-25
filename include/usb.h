#ifndef USB_H
#define USB_H

#include <stdint.h>

/* USB over xHCI controllers: keyboards, mice, hubs, sticks and disks. */
void usb_init(void);            /* finds the controllers and what is plugged in */
void usb_start(void);           /* from now on a process looks for what is plugged in and pulled out */
void usb_tick(void);            /* from the timer interrupt: what the controllers have to say */
/* The n-th device, or 0 if there are no more: a line about it. */
int usb_describe(int n, char* line, int max);

/* Sticks and disks. Each gets a new number, from 2 up, whenever it is plugged in. */
uint32_t usb_disk_next(uint32_t after);         /* the next one with a higher number, or 0 */
uint32_t usb_disk_sectors(uint32_t disk);       /* 0: it is gone */
uint32_t usb_disk_changes(void);                /* counts those that came and went */
int usb_disk_read(uint32_t disk, uint32_t lba, uint8_t* buffer);
int usb_disk_write(uint32_t disk, uint32_t lba, const uint8_t* buffer);
int usb_disk_flush(uint32_t disk);

#endif
