#ifndef BLOCK_CACHE_H
#define BLOCK_CACHE_H

#include <stdint.h>

void block_cache_init(void);
void block_cache_invalidate(void);
/* Under fs_lock(). Several sectors go past the cache, which never has anything newer than the disk. */
int block_cache_read(uint32_t lba, uint32_t count, uint8_t* buffer);
int block_cache_write(uint32_t lba, uint32_t count, const uint8_t* buffer);
int block_cache_read_sector(uint32_t lba, uint8_t* buffer);
int block_cache_write_sector(uint32_t lba, const uint8_t* buffer);

#endif
