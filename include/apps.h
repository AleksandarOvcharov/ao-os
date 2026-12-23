#ifndef APPS_H
#define APPS_H

#include <stdint.h>

/* The programs from apps/, built into the kernel (build/apps_data.c, made by tools/mkapps). */
typedef struct {
    const char* name;           /* "grep.aob" */
    const unsigned char* data;
    uint32_t size;
} app_t;

extern const app_t apps[];
extern const int app_count;

#endif
