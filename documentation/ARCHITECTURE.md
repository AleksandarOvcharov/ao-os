# Architecture

How AO OS works inside, and where to find it in the source.

- [Overview](#overview)
- [The source tree](#the-source-tree)
- [How it starts](#how-it-starts)
- [The disk](#the-disk)
- [Memory](#memory)
- [Processes and threads](#processes-and-threads)
- [Locks](#locks)
- [System calls](#system-calls)
- [Files](#files)
- [Drivers and interrupts](#drivers-and-interrupts)
- [Network](#network)
- [When something goes wrong](#when-something-goes-wrong)

More detail on single parts: [AOB.md](AOB.md) (programs), [EXT4.md](EXT4.md), [AODE.md](AODE.md) (the desktop),
[NETWORK.md](NETWORK.md).

## Overview

AO OS is a monolithic, modular kernel. Everything that is not a program runs in the kernel, and each subsystem has its own
folder and a small public header in `include/`.

```
 programs (.aob, ring 3)      snake, browser, the optional desktop, your own ...
 ───────────── int 0x80 ─────────────────────────────────────
 kernel (ring 0)
   syscall/       checks the arguments and the program's rights
   shell/ window/ the command line, and the windows that the desktop shows
   process/ thread/ ipc/ handle/       programs, pipes, open files
   fs/            VFS → FAT, ext4, ramfs, /dev, /proc
   net/           sockets → TCP, UDP, TLS → IP → network card
   memory/ smp/   pages, page tables, processors, locks
   drivers/       disks, USB, screen, keyboard, sound, network
 ────────────────────────────────────────────────────────────
 hardware
```

The shell is part of the kernel. A bug there can bring the system down, which is the price for keeping it simple. The
desktop is a program: when it crashes, the kernel starts it again and the windows stay.

## The source tree

| Folder | What is in it |
|--------|---------------|
| `bootloader/` | the BIOS boot loader (`stage1.asm`, `stage2/`) and the UEFI loader (`uefi/`) |
| `boot/` | the first instructions of the kernel, interrupt entries, the start of other processors |
| `kernel/core/` | `kernel_main`, the log, the panic screen |
| `kernel/arch/x86_64/` | GDT, IDT, APIC, ACPI, exceptions |
| `kernel/memory/`, `kernel/smp/` | pages, page tables, the heap; processors and locks |
| `kernel/process/`, `kernel/thread/`, `kernel/sync/` | the scheduler, signals, threads, sleeping locks |
| `kernel/handle/`, `kernel/ipc/` | open files and the terminal; pipes and shared memory |
| `kernel/aob/`, `kernel/syscall/` | loading programs; what they can ask for |
| `kernel/fs/` | `vfs/`, `fat/`, `ext4/`, `ramfs/`, `pseudo/` |
| `kernel/net/` | one folder for each protocol |
| `kernel/crypto/` | hashes, ciphers, curves and random numbers |
| `kernel/drivers/` | one folder for each kind of device |
| `kernel/shell/`, `kernel/editor/`, `kernel/installer/`, `kernel/user/` | the command line, `edit`, `install`, logging in |
| `kernel/window/` | the windows of programs and terminals, and what the desktop may ask for |
| `include/` | public headers; `ao.h`, `ao/` and `aoui.h` are for programs |
| `lib/` | the C library for programs |
| `apps/`, `examples/` | programs that come with AO OS, among them the desktop (`apps/desktop/aode/`), and examples |
| `tools/` | tools for the building computer, and all tests in `tools/tests/` |

## How it starts

**With a BIOS**

1. The BIOS loads `stage1` (512 bytes), which loads `stage2`.
2. `stage2` asks the BIOS for the memory map and a graphics mode, loads the kernel to 1 MB and switches to
   64-bit mode.

**With UEFI**, the firmware starts `/EFI/BOOT/BOOTX64.EFI`, which loads the same kernel and leaves the same information in
the same places.

**The kernel** (`kernel/core/kernel.c`) then sets up, in this order: the screen, the interrupt tables, memory, processes,
disks, the IOMMU before any driver that uses DMA, USB, sound, random numbers, the network, the file systems, keyboard and
mouse, and the other processors. At last it opens the boot menu (`kernel/window/bootmenu.c`) and starts what is chosen there:
the shell, the desktop or the installer.

## The disk

| Sectors | Content |
|---------|---------|
| 0 | `stage1`, and the description of the FAT volume once formatted |
| 1-6 | `stage2` |
| 7-2047 | the kernel, up to 2000 sectors (1000 KB) |
| 2048- | the FAT volume's tables and files |

The first 1 MB counts as reserved sectors of the FAT volume, so the boot loader and the volume fit together. With a
partition table, the same layout starts at AO OS's partition. The numbers are in `include/bootlayout.h`. On ext4 a small FAT
volume for UEFI comes first, see [EXT4.md](EXT4.md#ao-os-on-ext4).

## Memory

| Part | What it does |
|------|--------------|
| `memory/pmm.c` | knows which 4 KB pages are free. Some devices reach only the first 4 GB, so all others get pages above it while there are any |
| `memory/vmm/` | page tables: one set for the kernel, one for each program |
| `memory/memory.c` | `kmalloc`, a heap of 1 MB for small things in the kernel |
| `memory/protect.c` | the kernel's code is read-only, its data cannot run; SMEP and SMAP if the processor has them |

A program's memory:

| Part | Size at most | Address |
|------|--------------|---------|
| code and variables | 64 MB | random |
| heap | 1 GB | random |
| extra mappings | 8 | random |
| stack | 1 MB, and 256 KB for each further thread | random |

Pages are given when they are first touched. A program that touches anything else ends. The kernel reaches a program's
memory only through `copy_from_user` and `copy_to_user`, or in a short marked section (`include/usercopy.h`).

There is no swapping.

## Processes and threads

- There can be 256 processes and threads together. Process 0 is the kernel's first shell.
- Each processor (up to 16) has a queue of threads that are ready. One without work takes from the others, and halts if
  there is nothing.
- A thread runs for at most 50 ms before the next one gets its turn. The clock ticks 100 times a second.
- A thread that waits, for a disk, a key or a pipe, sleeps and takes no processor time.
- `ao_spawn` starts a program. There is no `fork`.

| File | Job |
|------|-----|
| `process/scheduler.c`, `process/queue.c` | who runs next |
| `process/create.c`, `process/lifecycle.c` | start and end |
| `process/areas.c` | the parts of a program's memory |
| `process/signal.c` | signals |
| `thread/` | threads, and waiting on a word in memory (`ao_wait`) |

## Locks

The kernel runs on all processors at once. There are three kinds of locks:

| Kind | For | Header |
|------|-----|--------|
| Spinlock | a few instructions, with interrupts off. Nobody sleeps with one | `spinlock.h` |
| Sleeping lock | long work such as a disk access | `kmutex.h`, `fs.h` |
| The common lock | what has no lock of its own: the screen, keyboard, mouse, sound, windows, USB and the shell's commands | `smp.h` |

They are always taken in the same order: a sleeping lock, the common lock, then spinlocks in the order listed in
`include/spinlock.h`. The kernel checks the order of the spinlocks and stops if one is taken out of turn, so a mistake
shows up at once and not as a rare hang.

## System calls

A program puts a number into `rax` and up to three values into `rbx`, `rcx` and `rdx`, and runs `int 0x80`.

1. `syscall/rights.c` checks whether the program said that it needs this ([rights](AOB.md#what-a-program-may-do)).
2. `syscall/dispatch.c` picks the function. `needs_common()` lists the calls behind the common lock.
3. The function checks every address before it uses it.

The numbers are in `include/ao/calls.h`, and the C functions for programs in `include/ao/`. A number never gets another
meaning, so old programs keep working.

## Files

```
ao_open, cat, ls
kernel/fs/fs.c               the lock for all file systems
kernel/fs/vfs/               finds the file system for a path
fat/  ext4/  ramfs/  pseudo/
kernel/drivers/storage/      partitions, block cache, disks
```

- A file system is a table of functions, `vfs_ops_t` in `include/vfs.h`.
- `/` is ext4 or FAT. Without either it is ramfs, in memory. `/tmp` is always ramfs.
- `kernel/fs/cache.c` keeps up to 8 MB of what was read lately, for all programs at once.
- `kernel/fs/system.c` makes the system folders, renews the programs in `/bin` after an update, and protects both.

## Drivers and interrupts

| Kind | Drivers |
|------|---------|
| Disks | IDE (`ata.c`), SATA (`ahci.c`), NVMe (`nvme.c`), eMMC (`mmc.c`), USB (`usb/storage.c`) |
| USB | xHCI controllers, hubs, keyboards, mice |
| Network | NE2000, virtio-net |
| Sound | Intel HD Audio, the PC speaker |
| Screen | the framebuffer from the loader, or 80x25 text |
| Input | PS/2 keyboard and mouse |
| Other | the clock, the serial port, ACPI for switching off, the IOMMU |

- A PCI driver says which kind of device it is for and gives a start function to `pci_start()` (`include/pci.h`).
- NVMe, SATA and IDE disks interrupt when they are done. eMMC and USB disks are asked again and again instead.
- All devices interrupt the first processor.
- With an Intel IOMMU (VT-d) a device reaches only the memory its driver gave it with `dma_alloc`.

## Network

```
net/http/  net/tls/          for wget and programs
net/transport/               TCP and UDP
net/firewall/                what may come in and go out
net/ip/    net/ip6/          IPv4 and IPv6
net/link/                    ARP and neighbors
drivers/net/nic.c            the network card
```

`net/dhcp/`, `net/dns/` and `net/config/` set it up. The whole network has one lock. TCP has a sliding window, congestion
control and fast retransmit.

## When something goes wrong

- **A fault in a program** ends only that program. The terminal and the serial port say why.
- **A fault in the kernel** stops everything and shows a blue screen with all registers.
- The kernel's log goes to the serial port. `make run` shows it in your terminal.

To find the function for an address (`RIP`):

```bash
x86_64-elf-addr2line -f -e build/ao-os.elf 0x123456
```
