#ifndef MOUSE_H
#define MOUSE_H

#include <stdint.h>

/* PS/2 mouse on the second port of the controller (IRQ12). */
void mouse_init(void);
void mouse_irq_handler(void);
/* From an interrupt: how far a mouse went (dy: down), the buttons held, the wheel (over 0: down). */
void mouse_moved(int dx, int dy, int buttons, int wheel);
/* Pointer position in pixels (in text mode: on a 640x400 area) and buttons:
 * bit 0 left, bit 1 right, bit 2 middle. */
void mouse_get(int* x, int* y, int* buttons);

/* What happened, in order. The driver queues these from the interrupt. */
typedef struct {
    int32_t type;       /* 1 moved, 2 button pressed, 3 button released, 4 wheel */
    int32_t x, y;       /* pixels */
    int32_t col, row;   /* the text cell under the pointer */
    int32_t buttons;    /* held after this event */
    int32_t button;     /* press/release: which one (1 left, 2 right, 4 middle); wheel: 1 down, -1 up */
} mouse_event_t;

int  mouse_next_event(mouse_event_t* out);   /* 1 if there was one */
void mouse_flush(void);

#endif
