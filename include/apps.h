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

/* Creates each program with create() (fat_create, ramfs_create). Returns how many were made. */
int apps_install(int (*create)(const char* name, const char* data, uint32_t size));

#endif
