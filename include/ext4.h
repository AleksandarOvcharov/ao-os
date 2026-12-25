#ifndef EXT4_H
#define EXT4_H

#include <stdint.h>
#include "fs.h"

/* ext2, ext3 and ext4, for reading (documentation/EXT4.md). All calls but the first are about the volume that
 * ext4_use() named last. Names are relative to its current directory. */
#define EXT4_VOLUMES 4
int ext4_mount(int volume, uint32_t disk, uint32_t start, int kind);     /* what partition_find() offers. 0 or -1 */
void ext4_use(int volume);
int ext4_read(const char* name, char* buffer, uint32_t* size, uint32_t max_size);
int ext4_read_at(const char* name, uint32_t offset, char* buffer, uint32_t len);
int ext4_list(fs_file_info_t** files, int* count);
int ext4_chdir(const char* name);
const char* ext4_getcwd(void);
void ext4_get_disk_info(uint32_t* total_kb, uint32_t* used_kb, uint32_t* free_kb);

#endif
