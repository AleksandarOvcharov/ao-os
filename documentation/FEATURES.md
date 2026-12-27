# Features and limits

What AO OS 2.0.0 "Nebula" can do, what it cannot, and what may come next.

## Features

| Area | What is there |
|------|---------------|
| Start | own boot loader for BIOS and UEFI, a menu with the screen resolution |
| Kernel | 64-bit, preemptive, up to 16 processors, 256 processes and threads |
| Memory | all of it is used, given at the first touch, random addresses |
| Protection | programs in ring 3 with their own memory and with rights; read-only kernel code, NX, SMEP, SMAP; Intel IOMMU |
| Programs | the `.aob` format, a C library, threads, pipes, shared memory, signals, services |
| File systems | FAT12, FAT16, FAT32 with long names, ext4 with a journal, ext2 and ext3 for reading, one in memory |
| Users | passwords, owners and permissions, on ext4 |
| Disks | IDE, SATA, NVMe, eMMC, USB; MBR and GPT |
| Devices | PS/2 and USB keyboards and mice, USB hubs, HD Audio sound |
| Network | IPv4, IPv6, TCP, UDP, DHCP, DNS, HTTP, TLS 1.2 and 1.3, a firewall |
| Screen | 640x480 to 1920x1080, or 80x25 text; Latin and Cyrillic letters, UTF-8 |
| Shell | history, Tab completion, pipes, background programs, a text editor |
| Desktop | windows, start menu with search, clipboard, several terminals, 15 programs |

## Limits

AO OS is a hobby project. It is tested in QEMU, not on real hardware, and its cryptography has not been audited. Do not
keep important data on it.

**Programs and shell**

- One `|` per line, no `>` or `<`, and no scripts.
- Ctrl+C does not reach the programs in a pipe.
- No floating point, no `FILE*`, no shared libraries, no ELF files, no `fork`.
- Signal handlers run one at a time, in a program's first thread.
- Shared memory: up to 16 pieces of 4 MB. Any program with `AO_START` can open them.
- A program that runs out of memory ends. There is no swapping.

**Files**

- Names have up to 255 bytes, and 63 in memory (`/tmp`).
- Memory file system: 128 files and folders, up to 4 MB each.
- FAT: no permissions. A name that fits 8.3 and mixes small and capital letters is stored in capitals.
- `mount` and `umount` do not last over a restart.
- ext4: see [EXT4.md](EXT4.md#limits).

**Disks and USB**

- Sectors of 512 bytes and at most 2 TB. No CD drives.
- NVMe: the first drive that works. SATA: up to 4 disks that are there from the start.
- eMMC and USB disks do not interrupt, so a slow one moves at most 6 MB a second while other programs are busy.
- USB needs an xHCI controller (computers since about 2012), and hubs work at USB 2 speed.
- USB sticks: only the first FAT or ext4 partition, and no exFAT or NTFS.
- When AO OS starts from a stick and the computer's own disk has AO OS too, it uses that disk.

**Screen, sound and desktop**

- Letters that are neither Latin nor Cyrillic are kept but not shown.
- Sound: no HDMI, no recording, no MP3. The volume is 70% after each start.
- 16 windows at once. More in [AODE.md](AODE.md#limits).
- Browser: text only, no pictures or scripts, pages up to 1 MB. Closing it logs out everywhere.

**Computer**

- UEFI without Secure Boot, 64-bit only. The boot menu cannot change the resolution there.
- The IOMMU of Intel only. Without one, devices reach all memory.
- The screen, input, sound, windows and USB share one lock, so they do not get faster with more processors.
- Laptops: see [INSTALL.md](INSTALL.md#what-works-on-real-hardware).

**Network**: see [NETWORK.md](NETWORK.md#limits).

## What may come next

- A first start on a real laptop
- Redirection (`>`, `<`) and scripts in the shell
- Several terminals without the desktop
- exFAT on USB sticks
- DMA for IDE disks
- Checking whether a certificate was revoked

What changed in each version is in the [changelog](CHANGELOG.md).
