#ifndef APPS_H
#define APPS_H

#include <stdint.h>

/* The programs from apps/, built into the kernel (build/apps_data.c, made by tools/mkapps) without their long runs of
 * zeros, which are half of them: data is pieces of "how many bytes, how many zeros follow them (16 bits each, the low
 * byte first), the bytes". */
typedef struct {
    const char* name;           /* "grep.aob" */
    const unsigned char* data;
    uint32_t packed;            /* the length of data */
    uint32_t size;              /* of the file */
} app_t;

extern const app_t apps[];
extern const int app_count;

#endif
