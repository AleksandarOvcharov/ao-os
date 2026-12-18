#ifndef MOUSE_H
#define MOUSE_H

/* PS/2 mouse on the second port of the controller (IRQ12). */
void mouse_init(void);
void mouse_irq_handler(void);
/* Pointer position in pixels (in text mode: on a 640x400 area) and buttons:
 * bit 0 left, bit 1 right, bit 2 middle. */
void mouse_get(int* x, int* y, int* buttons);

#endif
