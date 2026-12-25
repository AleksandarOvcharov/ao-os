/* The checksums of what is written. */
#include "ext4_internal.h"

static uint32_t table[256];

static void make_table(void) {
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0x82F63B78 : 0);
        table[i] = c;
    }
}

uint32_t crc32c(uint32_t crc, const void* data, uint32_t len) {
    if (!table[1]) make_table();
    for (const uint8_t* p = data; len--; p++) crc = crc >> 8 ^ table[(crc ^ *p) & 255];
    return crc;
}

/* The superblock is two sectors, its checksum is in the second, and a power cut can come between them. All that AO OS
 * changes is in the first one, so the checksum is kept as it is: the last four bytes of the name of the last mount
 * point, which nothing reads after its end, are chosen to make it right again. */
void super_seal(uint8_t super[1024]) {
    enum { SPARE = S_LAST_MOUNTED + 60 };
    if (vol->checksums != CRC32C) return;
    if (super[SPARE - 1]) memset(super + S_LAST_MOUNTED, 0, 60);
    uint32_t before = crc32c(~0u, super, SPARE), after = get32(super + S_CHECKSUM);
    for (int i = S_CHECKSUM - 1; i >= SPARE; i--) {     /* backwards from the sum to what must come out before the four bytes */
        uint32_t k = 0;
        while (table[k] >> 24 != after >> 24) k++;
        after = (after ^ table[k]) << 8 | (k ^ (i < SPARE + 4 ? 0 : super[i]));
    }
    put32(super + SPARE, before ^ after);
}

static uint16_t crc16(uint16_t crc, const void* data, uint32_t len) {
    for (const uint8_t* p = data; len--; p++) {
        crc ^= *p;
        for (int k = 0; k < 8; k++) crc = (uint16_t)(crc >> 1 ^ (crc & 1 ? 0xA001 : 0));
    }
    return crc;
}

uint16_t group_sum(uint32_t group, const uint8_t* g) {
    static const uint8_t none[2];
    uint32_t rest = vol->group_size - G_CHECKSUM - 2;
    if (vol->checksums == CRC16) {
        uint16_t c = crc16(crc16(crc16(0xFFFF, vol->uuid, 16), &group, 4), g, G_CHECKSUM);
        return rest ? crc16(c, g + G_CHECKSUM + 2, rest) : c;
    }
    return (uint16_t)crc32c(crc32c(crc32c(crc32c(vol->seed, &group, 4), g, G_CHECKSUM), none, 2), g + G_CHECKSUM + 2, rest);
}

uint32_t inode_seed(uint32_t number, const uint8_t* raw) { return crc32c(crc32c(vol->seed, &number, 4), raw + I_GENERATION, 4); }

static int has_high(const uint8_t* raw) { return vol->inode_size > 128 && get16(raw + I_EXTRA) >= 4; }

/* As it is stored: only half of it in a small inode. */
uint32_t inode_sum(uint32_t number, const uint8_t* raw) {
    static const uint8_t none[2];
    uint32_t c = crc32c(crc32c(inode_seed(number, raw), raw, I_CHECKSUM), none, 2);
    if (!has_high(raw)) return crc32c(c, raw + I_CHECKSUM + 2, vol->inode_size - I_CHECKSUM - 2) & 0xFFFF;
    c = crc32c(crc32c(c, raw + I_CHECKSUM + 2, I_CHECKSUM_HIGH - I_CHECKSUM - 2), none, 2);
    return crc32c(c, raw + I_CHECKSUM_HIGH + 2, vol->inode_size - I_CHECKSUM_HIGH - 2);
}
