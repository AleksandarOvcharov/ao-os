#ifndef AO_INSTALL_H
#define AO_INSTALL_H

/* SYS_INSTALL: putting AO OS on a disk. For root, and for a program with AO_DISK. Everything that asks the user is in the
 * program (apps/window/install.c); the kernel (kernel/installer/) says what is possible and does it.
 * As in calls.h, the integer types come from whoever includes it. */

#define INSTALL_PLACES  1       /* a: install_place_t[INSTALL_MOST]. How many, the disk AO OS started from first; 0: it cannot be written to */
#define INSTALL_RUN     2       /* a: install_place_t*, one of those; b: file system | INSTALL_DESKTOP. Only returns if it failed:
                                 * all files wait for it, and after it only a restart makes sense. For a thread of its own */
#define INSTALL_STATE   3       /* a: install_state_t* */
#define INSTALL_RESTART 4       /* once it is INSTALL_DONE. Without this the computer restarts after half a minute */

#define INSTALL_MOST 8

enum { INSTALL_FAT12, INSTALL_FAT16, INSTALL_FAT32, INSTALL_EXT4, INSTALL_KINDS };
#define INSTALL_DESKTOP 16      /* the desktop starts at boot */

enum { INSTALL_HERE, INSTALL_WHOLE_DISK, INSTALL_FREE_SPACE };

typedef struct {
    uint32_t disk, start, sectors;      /* sectors of 512 bytes */
    uint32_t disk_sectors;
    int32_t how;                        /* INSTALL_HERE: over the AO OS that runs, INSTALL_WHOLE_DISK, INSTALL_FREE_SPACE */
    uint32_t fits, too_large;           /* a bit for each file system. In neither: the place is too small for it */
    char name[24];                      /* "internal NVMe drive" */
} install_place_t;

enum { INSTALL_IDLE, INSTALL_BOOT, INSTALL_FORMAT, INSTALL_FILES, INSTALL_FINISH, INSTALL_DONE };
typedef struct { int32_t stage, percent; } install_state_t;

/* What INSTALL_RUN returns */
#define INSTALL_REFUSED      (-1)       /* not root, not one of the places, or a file system that does not fit */
#define INSTALL_READ_ERROR   (-2)
#define INSTALL_WRITE_ERROR  (-3)

#endif
