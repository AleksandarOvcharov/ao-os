/* Reads the DMAR table: which IOMMU has which devices, and what memory the firmware needs for some of them. */
#include "dmar.h"
#include "pci.h"
#include "string.h"

static uint16_t get16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint64_t get64(const uint8_t* p) { uint64_t v; memcpy(&v, p, 8); return v; }

/* A device is given by the bridges on the way to it. */
static int read_scope(const uint8_t* p, const uint8_t* end, dmar_scope_t* out) {
    while (p < end) {
        if (end - p < 6 || p[1] < 8 || p[1] > end - p || p[1] & 1) return -1;
        uint8_t type = p[0], bus = p[5];
        const uint8_t *hop = p + 6, *last = p + p[1] - 2;
        for (; hop < last; hop += 2) bus = (uint8_t)(pci_config_read32(bus, hop[0] & 31, hop[1] & 7, 0x18) >> 8);
        if (type == 1 || type == 2) {                       /* the others are interrupt controllers and timers */
            if (out->count == DMAR_DEVICES) return -1;
            uint16_t id = (uint16_t)(bus << 8 | (last[0] & 31) << 3 | (last[1] & 7));
            dmar_range_t r = { id, id };
            if (type == 2) {                                /* a bridge, for all that is behind it */
                uint32_t buses = pci_config_read32(bus, last[0] & 31, last[1] & 7, 0x18);
                r.first = (uint16_t)(buses & 0xFF00);
                r.last = (uint16_t)((buses >> 8 & 0xFF00) | 0xFF);
            }
            out->ranges[out->count++] = r;
        }
        p += p[1];
    }
    return 0;
}

int dmar_parse(const uint8_t* table, uint32_t length, dmar_t* out) {
    memset(out, 0, sizeof *out);
    for (uint32_t at = 48; at < length; ) {
        const uint8_t* p = table + at;
        if (length - at < 4) return -1;
        uint16_t type = get16(p), size = get16(p + 2);
        if (size < 4 || size > length - at) return -1;
        if (type == 0) {
            if (size < 16 || out->nunits == DMAR_UNITS) return -1;
            dmar_unit_t* u = &out->units[out->nunits++];
            u->rest = p[4] & 1;
            u->registers = get64(p + 8);
            if (!u->registers || u->registers & 0xFFF || read_scope(p + 16, p + size, &u->scope) != 0) return -1;
        } else if (type == 1) {
            if (size < 24 || out->nregions == DMAR_REGIONS) return -1;
            dmar_region_t* r = &out->regions[out->nregions++];
            r->from = get64(p + 8);
            r->to = get64(p + 16);
            if (r->to < r->from || r->to - r->from >= 1ull << 32 || read_scope(p + 24, p + size, &r->scope) != 0) return -1;
        }
        at += size;
    }
    return out->nunits ? 0 : -1;
}

int dmar_has(const dmar_scope_t* scope, uint16_t source) {
    for (int i = 0; i < scope->count; i++) if (source >= scope->ranges[i].first && source <= scope->ranges[i].last) return 1;
    return 0;
}

const dmar_unit_t* dmar_unit_of(const dmar_t* d, uint16_t source) {
    const dmar_unit_t* rest = 0;
    for (int i = 0; i < d->nunits; i++) {
        if (dmar_has(&d->units[i].scope, source)) return &d->units[i];
        if (d->units[i].rest) rest = &d->units[i];
    }
    return rest;
}
