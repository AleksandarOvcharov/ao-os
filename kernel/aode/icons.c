/* Drawing the desktop's icons. The pictures are in icons_data.c. */
#include "aode_internal.h"
#include "icons.h"
#include "string.h"

void icon_draw(canvas_t* c, int x, int y, const char* name) {
    const icon_t* icon = 0;
    for (int i = 0; i < icon_count; i++) if (strcmp(icons[i].name, name) == 0) icon = &icons[i];
    if (!icon) return;
    for (int j = 0; j < ICON_SIZE; j++) {
        int py = y + j - c->y;
        if (py < 0 || py >= c->h) continue;
        for (int i = 0; i < ICON_SIZE; i++) {
            int px = x + i - c->x;
            if (px < 0 || px >= c->w) continue;
            uint32_t top = icon->colors[icon->pixels[j * ICON_SIZE + i]];
            uint32_t* p = &c->pixels[py * c->w + px];
            *p = mix_color(*p, top, top >> 24);
        }
    }
}
