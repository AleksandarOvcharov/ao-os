#ifndef DMAR_H
#define DMAR_H

#include <stdint.h>

/* The firmware's table of IOMMUs. Devices are written as bus << 8 | slot << 3 | function. */
#define DMAR_UNITS   8
#define DMAR_REGIONS 16
#define DMAR_DEVICES 16

typedef struct { uint16_t first, last; } dmar_range_t;
typedef struct { dmar_range_t ranges[DMAR_DEVICES]; int count; } dmar_scope_t;
typedef struct { uint64_t registers; int rest; dmar_scope_t scope; } dmar_unit_t;     /* rest: all that no other unit has */
typedef struct { uint64_t from, to; dmar_scope_t scope; } dmar_region_t;              /* memory the firmware wants these devices to keep; to: its last byte */

typedef struct {
    dmar_unit_t units[DMAR_UNITS];
    dmar_region_t regions[DMAR_REGIONS];
    int nunits, nregions;
} dmar_t;

int dmar_parse(const uint8_t* table, uint32_t length, dmar_t* out);     /* 0, or -1: it cannot be relied on */
int dmar_has(const dmar_scope_t* scope, uint16_t source);
const dmar_unit_t* dmar_unit_of(const dmar_t* d, uint16_t source);

#endif
