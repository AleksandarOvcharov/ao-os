# AO OS - Aleksandar Ovcharov's Operating System

A 64-bit x86-64 operating system written in C and Assembly with a custom bootloader and terminal-based interface.

## Features

- **Custom 2-Stage Bootloader**: No GRUB dependency, boots directly into 64-bit long mode with E820 memory detection
- **64-bit Long Mode**: Full x86-64 kernel with proper GDT, TSS, and 4-level paging
- **Memory Management**: E820 memory map, bitmap PMM (up to 4 GB), VMM with 4-level page tables
- **Process Management**: Process creation, background user jobs, round-robin scheduler, preemptive context switching
- **User Mode (Ring 3)**: User programs run in ring 3 with kernel/user separation via GDT and page tables
- **CPU Exception Handling**: All 22 CPU exceptions (ISR 0-21) with blue-screen register dump
- **Enhanced CPUID**: Brand string, feature flags (SSE, AVX, NX...), family/model/stepping
- **VGA Text Mode**: 80x25 color text display with 1000-line scrollback (PageUp/PageDown)
- **Interrupt-Driven Keyboard**: PS/2 keyboard via IRQ1 with ring buffer (no polling)
- **FAT12/FAT16/FAT32 Filesystems**: Auto-detected, persistent read/write storage with subdirectory support
- **AOB + ELF Executables**: Custom AOB binaries and ELF64 `ET_EXEC` user programs with syscall API
- **Per-Process Page Tables**: User processes run with private CR3 address spaces and isolated user pages
- **VFS + Block Cache**: FAT/RAMFS are mounted through a VFS mount table with cached sector I/O for FAT
- **PCI + Networking**: PCI scan, IRQ-driven NE2000 driver, DHCP, ARP, IPv4 routing via gateway, ICMP ping, UDP, DNS resolver, multi-connection TCP with retransmission and flow control, and an HTTP/1.1 client (`wget`) that reaches the real internet through QEMU user-mode networking. HTTPS/TLS is not supported yet
- **40+ Shell Commands**: File operations, directory navigation, text editor, system tools, process management (`ps`, `kill`)
- **Interactive Shell**: Command history, colored prompts, working directory display
- Serial console output for debugging (COM1)

## Requirements

- NASM (Netwide Assembler)
- GCC cross-compiler (`x86_64-elf-gcc`)
- GNU Make
- QEMU (for testing)
- A host C compiler (`gcc`/`cc`) for `make test-fat` / `make test-net`; AO OS builds its own FAT formatter and checker (`tools/mkfs-ao.c`, `tools/fsck-ao.c`), so dosfstools is not needed

## Building and Running

### Prerequisites

- `x86_64-elf-gcc` cross-compiler
- `nasm` assembler
- `qemu-system-x86_64` for testing
- Nothing extra for `make test-fat` (it uses `tools/mkfs-ao.c` and `tools/fsck-ao.c`; set `MKFS_FAT` / `FSCK_FAT` to cross-check with dosfstools)

### Build Commands

```bash
make          # Build the OS
make run      # Run in QEMU (with serial console output)
make run-disk # Run with a second FAT12 floppy disk
make test-fat # FAT12/16/32 boundary, multi-cluster, reuse and corruption tests
make test-net # Host unit tests for network checksums, DNS and HTTP parsing
make clean    # Clean build files
```

The installer offers FAT12, FAT16, and FAT32. FAT16 is the default recommendation;
FAT32 requires a disk large enough to contain at least 65,525 data clusters. The
development image is 64 MiB so every installer option produces a valid FAT type.
The first 512 sectors are reserved for the AO bootloader and raw kernel, allowing
the installed FAT volume and the custom boot path to coexist.

`make test-fat` runs the production FAT driver against file-backed ATA images:
2 MiB FAT12, 32 MiB FAT16, and 128 MiB FAT32. It covers multi-cluster files,
cluster deletion/reuse, expanding directories, corrupted chains, and external
validation with AO OS's own `fsck-ao`.

### Debugging

The kernel outputs debug logs to both VGA display and serial console (COM1). When running with `make run`, kernel logs will appear in your terminal via QEMU's serial output. CPU exceptions are also logged to serial with register values.

## Running

### With QEMU
```bash
make run
```

### With VirtualBox or other VM
Mount the `ao-os.iso` file as a disk image and boot from it.

## Cleaning

```bash
make clean
```

## Project Structure

```
ao-os/
├── bootloader/        # Custom 2-stage bootloader
│   ├── stage1.asm     # Stage 1 MBR (512 bytes)
│   └── stage2.asm     # Stage 2: boot menu, A20, 64-bit mode transition
├── boot/              # Kernel entry and low-level assembly
│   ├── boot.asm       # Kernel entry point (_start)
│   ├── interrupt.asm  # ISR 0-21 exception handlers, IRQ0/1, syscall handler
│   └── gdt.asm        # GDT (code/data/TSS segments) and TSS
├── kernel/            # Kernel source code
│   ├── kernel.c       # Kernel main and initialization
│   ├── shell.c        # Shell main loop
│   ├── idt.c          # IDT setup and PIC remapping
│   ├── gdt.c          # GDT/TSS runtime initialization
│   ├── exception.c    # CPU exception handler (blue screen + register dump)
│   ├── panic.c        # Kernel panic (red screen)
│   ├── cpu.c          # CPUID detection
│   ├── syscall.c      # Syscall dispatcher
│   ├── drivers/       # Device drivers (organized by subsystem)
│   │   ├── display/   # VGA/terminal display
│   │   │   ├── vga.c          # VGA hardware: color, cursor, rendering
│   │   │   ├── terminal.c     # Terminal buffer: text output, scrolling
│   │   │   └── display_internal.h  # Shared state between vga/terminal
│   │   ├── input/     # Keyboard input
│   │   │   ├── keyboard.c     # IRQ1 handler, ring buffer, getchar
│   │   │   ├── scancode.c     # PS/2 scancode tables and translation
│   │   │   └── scancode.h     # Internal scancode API
│   │   ├── storage/   # Disk I/O
│   │   │   ├── ata.c          # ATA PIO driver with timeout protection
│   │   │   └── block_cache.c  # Write-through sector cache
│   │   ├── pci/       # PCI configuration-space scanning
│   │   │   └── pci.c
│   │   ├── serial/    # Serial communication
│   │   │   └── serial.c       # COM1 serial port driver
│   │   └── time/      # Timing and clock
│   │       ├── timer.c        # PIT timer driver (100 Hz)
│   │       └── rtc.c          # CMOS real-time clock
│   ├── fs/            # Filesystem
│   │   ├── fs.c       # Filesystem abstraction layer
│   │   ├── vfs.c      # Virtual filesystem root dispatcher
│   │   ├── fat.c      # Shared FAT12/FAT16/FAT32 implementation
│   │   ├── fat12.c    # Retained legacy FAT12 source (not linked)
│   │   └── ramfs.c    # RAM filesystem fallback
│   ├── exec/          # Executable loaders
│   │   └── elf.c      # ELF64 ET_EXEC loader
│   ├── net/           # Network stack bootstrap
│   │   └── net.c      # Device detection and protocol-layer skeleton
│   ├── memory/        # Memory management
│   │   ├── pmm.c      # Physical page frame allocator (bitmap, E820)
│   │   ├── vmm.c      # Virtual memory manager (4-level page tables)
│   │   └── memory.c   # Kernel heap allocator (kmalloc/kfree)
│   ├── shell/         # Shell commands
│   │   └── commands.c # 40+ built-in commands
│   ├── editor/        # Text editor
│   │   └── editor.c   # In-OS text editor with status bar
│   ├── process/       # Process management
│   │   └── process.c  # Process creation, scheduler, context switching
│   ├── aob/           # AOB executable loader
│   │   └── aob.c      # AOB format parser and executor
│   ├── installer/     # OS installer
│   │   └── installer.c
│   ├── system/        # System utilities
│   │   └── system.c   # Reboot/shutdown
│   └── lib/           # Library functions
│       └── string.c   # String utilities
├── include/           # Header files
├── documentation/     # Documentation
├── tools/tests/       # Host-side FAT integration and corruption tests
├── linker.ld          # Linker script (kernel at 1MB)
└── Makefile           # Build system
```

## Available Commands

- `help` - Display available commands
- `clear` - Clear the screen
- `echo <text>` - Print text to the screen
- `about` - Display OS information with colors
- `kernel -v` or `kernel --version` - Display kernel version and build information
- `sysinfo` - Display system information (CPU, RAM, uptime)
- `diskinfo` - Display disk controller information
- `netstat` - Display PCI/network stack status
- `ping <ipv4>` - Send an ARP request or ICMP echo packet through the network stack
- `udp-send <ip> <port> <text>` / `udp-listen` - Send UDP text and display the last received UDP packet
- `sconsole --status` - Display serial console status
- `ls` - List files and directories in the active filesystem
- `cat <filename>` - Display file contents
- `edit <filename>` - Edit file with simple text editor (ESC to save)
- `write <filename> <content>` - Create or modify a file
- `rm <filename>` - Remove a file
- `touch <filename>` - Create an empty file
- `mkdir <dirname>` / `rmdir <dirname>` - Create or remove an empty directory
- `cd <dirname>` / `pwd` - Navigate and display the current directory
- `mount <type> <path>` / `umount <path>` / `mounts` - Manage and list VFS mounts
- `cat /proc/processes`, `cat /dev/null`, `cat /dev/zero` - Use pseudo-filesystems and devices
- `install` - Reinstall AO OS using FAT12, FAT16, or FAT32
- `*.aob` / `*.elf` - Run AOB or ELF64 user executables; append `&` for background execution
- `mem` - Display memory usage statistics
- `uptime` - Display system uptime
- `color <fg>` - Change text color (e.g., `color light_green`)
- `reboot` - Reboot the system
- `shutdown` - Shutdown the system

### Available Colors

black, blue, green, cyan, red, magenta, brown, light_grey, dark_grey, 
light_blue, light_green, light_cyan, light_red, light_magenta, yellow, white

## Architecture

```
bootloader --> kernel --> drivers --> fs --> memory --> process --> user programs
     |            |          |         |       |           |            |
  stage1/2    kernel.c    vga.c     fat.c   pmm.c    scheduler     AOB format
              gdt/idt    keyboard   ramfs   vmm.c   context switch  syscalls
                          timer             heap    ring 3 support  int 0x80
```

### Process Model

AO OS implements a preemptive multitasking kernel with ring 0/ring 3 separation:

- **Kernel process (PID 0)** runs the shell in ring 0
- **User processes (PID 1+)** execute AOB or ELF64 binaries in ring 3 (user mode)
- **Round-robin scheduler** with 50ms time quantum, driven by PIT timer at 100Hz
- **Background jobs**: `.aob` and `.elf` programs can run detached with `&`, allowing multiple isolated user processes to share CPU time
- **waitpid/sleep**: user programs can wait for child process exit and sleep on scheduler wakeup ticks
- **Context switching** saves/restores all 15 GPRs + CPU interrupt frame (RIP, CS, RFLAGS, RSP, SS)
- **TSS** provides RSP0 for automatic ring 3 -> ring 0 stack switching on interrupts
- **Syscall interface** via `int 0x80` allows user programs to request kernel services

## Limitations

- Process cleanup frees private user pages and private page-table hierarchy pages; full parent/child ownership tracking is still basic
- FAT creation currently uses 8.3 names; LFN creation and permissions are not supported
- VFS has mount/umount commands, `/proc`, and `/dev`, but lacks per-mount CWD tracking and persistent multi-disk mount configuration
- Network code supports IRQ-driven NE2000 RX/TX, ARP cache/retries/expiry, IPv4 dispatch, ICMP echo handling, and basic UDP send/receive; routing, TCP, and virtio-net data path are not complete yet
- ELF support is limited to static ELF64 `ET_EXEC` load segments; no dynamic linker yet
- No inter-process communication (IPC)
- No signals or asynchronous event delivery

## Roadmap

- [ ] virtio-net TX/RX data path
- [ ] IPv4 routing table and TCP implementation
- [ ] More complete UDP sockets and multi-listener dispatch
- [ ] Better packet timeout tuning and interrupt diagnostics
- [ ] Multiple physical block-device mounting under `/mnt`
- [ ] Parent/child process ownership and richer zombie accounting
- [ ] ELF relocation, PIE, and dynamic linking support
- [ ] FAT write optimizations and long-name creation
- [ ] Graphics mode (VESA framebuffer)
- [ ] IPC mechanisms (pipes, shared memory)

## Documentation

For detailed documentation, see the `documentation/` folder:
- **BUILD.md** - Detailed build instructions and toolchain setup
- **FEATURES.md** - Comprehensive feature list and roadmap
- **CHANGELOG.md** - Version history and changes
- **CONTRIBUTING.md** - Guidelines for contributing

## License

MIT License - Feel free to use and modify.

## Author

Aleksandar Ovcharov
