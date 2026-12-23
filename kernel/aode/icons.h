#ifndef AODE_ICONS_H
#define AODE_ICONS_H

/* Between icons.c, which draws the icons, and icons_data.c, which tools/icons.py makes */

#include <stdint.h>

#define ICON_SIZE 48

typedef struct {
    const char* name;           /* of the program, without ".aob" */
    const uint32_t* colors;     /* 0xAARRGGBB, alpha 0 is see-through */
    const uint8_t* pixels;      /* ICON_SIZE rows, each pixel a number in colors */
} icon_t;

extern const icon_t icons[];
extern const int icon_count;

#endif
