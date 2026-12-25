#ifndef FAT_H
#define FAT_H

#include <stdint.h>

typedef enum {
    FAT_TYPE_NONE = 0,
    FAT_TYPE_12 = 12,
    FAT_TYPE_16 = 16,
    FAT_TYPE_32 = 32
} fat_type_t;

/* Several volumes may be mounted. Number 0 is the one AO OS runs from; all calls but these three are about
 * the one that fat_use() named last. */
#define FAT_VOLUMES 4
void fat_init(void);                            /* finds volume 0 and uses it */
int fat_mount(int volume, uint32_t disk, uint32_t start, int kind);      /* what partition_find() offers. 0 or -1 */
void fat_use(int volume);
uint32_t fat_disk(void);                        /* the disk of the volume in use */
uint32_t fat_sectors(void);                     /* and how much of it the volume takes */
int fat_available(void);
fat_type_t fat_get_type(void);
int fat_create(const char* name, const char* data, uint32_t size);
int fat_read(const char* name, char* buffer, uint32_t* size, uint32_t max_size);
int fat_read_at(const char* name, uint32_t offset, char* buffer, uint32_t len);
int fat_write_at(const char* name, uint32_t offset, const char* data, uint32_t len);
int fat_append(const char* name, const char* data, uint32_t len);
int fat_delete(const char* name);
int fat_list(void** entries, int* count);
int fat_mkdir(const char* name);
int fat_rmdir(const char* name);
int fat_rename(const char* from, const char* to);     /* in the current directory; -1 if to is there */
int fat_chdir(const char* name);
const char* fat_getcwd(void);
void fat_get_disk_info(uint32_t* total_kb, uint32_t* used_kb, uint32_t* free_kb);

#endif
