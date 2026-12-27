/* Drawing icons. The pictures are in icons_data.c. */
#include "../aode_internal.h"
#include "icons.h"
#include "string.h"

int icon_known(const char* name) {
    for (int i = 0; i < icon_count; i++) if (strcmp(icons[i].name, name) == 0) return 1;
    return 0;
}

int icon_draw(canvas_t* c, int x, int y, const char* name, int size) {
    const icon_t* icon = 0;
    for (int i = 0; i < icon_count; i++) if (icons[i].size == size && strcmp(icons[i].name, name) == 0) icon = &icons[i];
    if (!icon) return 0;
    for (int j = 0; j < size; j++) {
        int py = y + j - c->y;
        if (py < 0 || py >= c->h) continue;
        for (int i = 0; i < size; i++) {
            int px = x + i - c->x;
            if (px < 0 || px >= c->w) continue;
            uint32_t top = icon->colors[icon->pixels[j * size + i]];
            uint32_t* p = &c->pixels[py * c->w + px];
            *p = mix_color(*p, top, top >> 24);
        }
    }
    return 1;
}
