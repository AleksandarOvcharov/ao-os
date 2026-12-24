#ifndef PAINT_H
#define PAINT_H

/* paint.aob: main.c has the window and the drawing, file.c the files, bmp.h what is in them. */

#include "aoui.h"

#define MAX_W 1920
#define MAX_H 1200

extern uint8_t* pic;                    /* w * h times blue, green, red */
extern int w, h, dirty;
extern char name[256];                  /* of the file, or empty */

static inline uint8_t* at(int x, int y) { return pic + ((size_t)y * (size_t)w + (size_t)x) * 3; }

/* main.c */
int resize(int new_w, int new_h);       /* room for a picture of this size. 0, or -1 and everything is as it was */
void clear(void);

/* file.c */
void open_picture(const char* file);
int write_picture(const char* file);    /* 0 or -1 */

#endif
