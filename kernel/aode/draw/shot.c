/* Print Screen: a picture of the screen in the user's folder, as screen1.bmp, screen2.bmp and so on */
#include "../wm/wm.h"
#include "fs.h"
#include "process.h"
#include "string.h"

#define STRIP_H 16
#define MAX_W   1920
#define HEAD    54

static uint32_t pixels[STRIP_H * MAX_W];
static uint8_t rows[HEAD + STRIP_H * MAX_W * 3];

/* The first name that is free, or 0. */
static int free_name(char* name) {
    char c;
    for (int i = 1; i < 100; i++) {
        size_t n = strlen(strcat(strcpy(name, process_get_current()->home), "/screen"));
        if (i > 9) name[n++] = (char)('0' + i / 10);
        name[n++] = (char)('0' + i % 10);
        strcpy(name + n, ".bmp");
        if (fs_read_at(name, 0, &c, 1) < 0) return 1;
    }
    return 0;
}

static void number(int at, uint32_t v) { for (int i = 0; i < 4; i++) rows[at + i] = (uint8_t)(v >> 8 * i); }

void screenshot(int w, int h) {
    char name[48], said[64] = "Saved as ";
    uint32_t row = (uint32_t)(w * 3 + 3) / 4 * 4, size = row * (uint32_t)h, at = HEAD;
    if (w > MAX_W || !free_name(name)) { tray_tell("No picture of the screen", "screen1.bmp to 99 are taken."); return; }
    memset(rows, 0, HEAD);
    rows[0] = 'B';
    rows[1] = 'M';
    number(2, HEAD + size);
    number(10, HEAD);
    number(14, 40);
    number(18, (uint32_t)w);
    number(22, (uint32_t)h);
    number(26, 1 | 24 << 16);
    number(34, size);
    int ok = fs_create(name, (const char*)rows, HEAD) == 0;
    for (int y = h; y > 0 && ok; ) {            /* the file starts with the lowest row */
        int n = y < STRIP_H ? y : STRIP_H;
        y -= n;
        canvas_t c = { pixels, 0, y, w, n };
        compose_strip(&c);
        uint8_t* out = rows;
        for (int r = n - 1; r >= 0; r--) {
            for (int x = 0; x < w; x++) {
                uint32_t p = pixels[r * w + x];
                *out++ = (uint8_t)p;
                *out++ = (uint8_t)(p >> 8);
                *out++ = (uint8_t)(p >> 16);
            }
            for (uint32_t i = (uint32_t)w * 3; i < row; i++) *out++ = 0;
        }
        ok = fs_write_at(name, at, (const char*)rows, row * (uint32_t)n) == 0;
        at += row * (uint32_t)n;
    }
    if (!ok) fs_delete(name);
    strcpy(said + strlen(said), name);
    if (ok) tray_tell("Picture of the screen", said);
    else tray_tell("No picture of the screen", "The disk is full.");
}
