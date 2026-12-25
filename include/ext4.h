#ifndef EXT4_H
#define EXT4_H

#include <stdint.h>
#include "fs.h"

/* ext4, and ext2 and ext3 for reading (documentation/EXT4.md). All calls but the first are about the volume that
 * ext4_use() named last. Names are relative to its current directory. On volume 0, AO OS's own, fs_user() may do
 * what the owner and the mode of a file let them. */
#define EXT4_VOLUMES 4
int ext4_mount(int volume, uint32_t disk, uint32_t start, int kind);     /* what partition_find() offers. 0 or -1 */
int ext4_format(uint32_t disk, uint32_t start, uint32_t sectors, const uint8_t id[16]);    /* an empty volume; id: random bytes */
void ext4_use(int volume);
const char* ext4_name(void);
int ext4_read(const char* name, char* buffer, uint32_t* size, uint32_t max_size);
int ext4_read_at(const char* name, uint32_t offset, char* buffer, uint32_t len);
int ext4_create(const char* name, const char* data, uint32_t size);     /* the whole file; one that is there has its old contents until all is written */
int ext4_write_at(const char* name, uint32_t offset, const char* data, uint32_t len);
int ext4_delete(const char* name);
int ext4_rename(const char* from, const char* to);     /* in the current directory; -1 if to is there */
int ext4_mkdir(const char* name);
int ext4_rmdir(const char* name);
int ext4_get_access(const char* name, fs_access_t* a);
int ext4_set_access(const char* name, const fs_access_t* a);
int ext4_list(fs_file_info_t** files, int* count);
int ext4_chdir(const char* name);
const char* ext4_getcwd(void);
void ext4_get_disk_info(uint32_t* total_kb, uint32_t* used_kb, uint32_t* free_kb);

#endif
