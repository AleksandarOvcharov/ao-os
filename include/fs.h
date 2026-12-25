#ifndef FS_H
#define FS_H

#include <stdint.h>

#define FS_MAX_FILENAME 256
#define FS_MAX_FILESIZE 16384  // 32 clusters * 512 bytes

#define FS_BIN  "/bin/"         /* the programs that come with AO OS */
#define FS_BOOT "/boot"         /* the volume that UEFI starts from, if it is not / */
#define FS_HOME "/user"         /* where a shell starts: the user's own files */

typedef struct {
    char name[FS_MAX_FILENAME];
    uint32_t size;
    uint8_t used;
    uint8_t is_directory;
} fs_file_info_t;

void fs_init(void);
/* Hold these around several fs_* calls that must see one directory. A process may take the lock again. */
void fs_lock(void);
int fs_try_lock(void);         /* 1 if it is held now, 0 at once if another process has it */
void fs_unlock(void);
int fs_create(const char* name, const char* data, uint32_t size);
int fs_read(const char* name, char* buffer, uint32_t* size, uint32_t max_size);
int fs_read_at(const char* name, uint32_t offset, char* buffer, uint32_t len);
int fs_write_at(const char* name, uint32_t offset, const char* data, uint32_t len);
int fs_delete(const char* name);
int fs_list(fs_file_info_t** files, int* count);
const char* fs_get_type(void);
int fs_mkdir(const char* name);
int fs_rmdir(const char* name);
int fs_rename(const char* path, const char* name);  /* a file or folder gets a new name where it is; -1 if that one is taken */
int fs_chdir(const char* name);
const char* fs_getcwd(void);                    /* the calling process's */
int fs_go(const char* dir);                     /* inside fs_lock(): work in dir until fs_unlock(). 0, or -1 */
int fs_cwd_lost(void);                          /* 1 if the current directory was removed; it is / then */
void fs_get_disk_info(uint32_t* total_kb, uint32_t* used_kb, uint32_t* free_kb);
int fs_mount(const char* type, const char* path);
int fs_umount(const char* path);
int fs_is_system(const char* name);             /* 1: AO OS needs it, and it cannot be written or deleted */
int fs_system_ready(void);                      /* 1: the disk has all system files, of this version */
int fs_mounts(char* buffer, uint32_t* size, uint32_t max_size);

#endif
