#ifndef BOOTLAYOUT_H
#define BOOTLAYOUT_H

/* The start of the boot disk, ahead of any filesystem:
 *   sector 0       stage1 (and the BPB once formatted)
 *   sectors 1-4    stage2
 *   sectors 5-     the kernel, at most BOOT_KERNEL_MAX_SECTORS (the Makefile
 *                  reads the number from here and checks the kernel fits)
 * The FAT volume counts all of this as reserved sectors. */
#define BOOT_KERNEL_LBA          5
#define BOOT_KERNEL_MAX_SECTORS  1536     /* 768 KiB */
#define BOOT_RESERVED_SECTORS    2048     /* 1 MiB */

#endif
