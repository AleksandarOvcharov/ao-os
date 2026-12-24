#ifndef BOOTLAYOUT_H
#define BOOTLAYOUT_H

/* The start of the boot disk, or of AO OS's partition on it, ahead of any filesystem:
 *   sector 0       stage1 (and the BPB once formatted)
 *   sectors 1-6    stage2
 *   sectors 7-     the kernel, at most BOOT_KERNEL_MAX_SECTORS (the Makefile
 *                  reads the number from here and checks the kernel fits)
 * The FAT volume counts all of this as reserved sectors. A disk with a GPT has stage1 in its own first sector too. */
#define BOOT_STAGE2_SECTORS      6
#define BOOT_KERNEL_LBA          7
#define BOOT_KERNEL_MAX_SECTORS  2000     /* 1000 KiB; the linker script stops it at 1 MiB */
#define BOOT_RESERVED_SECTORS    2048     /* 1 MiB */

/* Memory for the kernel's variables (linker.ld): the UEFI loader makes sure that it is free. */
#define BOOT_BSS_START 0xA00000ull
#define BOOT_BSS_END   0x1000000ull

#endif
