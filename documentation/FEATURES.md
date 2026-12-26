# AO OS Features

## AO-OS Features (v2.0.0 - Nebula)

### Core System
- Child processes and signals: `ao_spawn`/`ao_waitpid`/`ao_kill`, user handlers, Ctrl+C
- Threads, locks and conditions; pipes, and children with a pipe or a file as input, output or errors (`ao_spawn_with`)
- Memory shared by name between programs (`ao_shared`)
- Services: started with the system, again when they fail (`service`, `/etc/services.cfg`)
- A C library for programs with `main`, `printf`, `malloc` and strings (`lib/`)
- **Custom 2-Stage Bootloader**: Replaces GRUB, full control over boot sequence
  - Stage 1 (MBR): Loads stage 2 from disk
  - Stage 2: Interactive boot menu, A20 line, 64-bit mode transition, kernel loading
- **Kernel**: 64-bit long mode kernel written in C and Assembly
- **Global Descriptor Table (GDT)**: in assembly
  - Null, kernel code (0x08), kernel data (0x10), user data (0x28), user code (0x30), and from 0x38 a TSS of 16 bytes for each processor
  - 64-bit long mode descriptors with proper flags
  - Runtime GDT reload with far return for CS and data segment refresh
- **Task State Segment (TSS)**:
  - One for each processor, filled in at runtime; its selector also says which processor this is
  - RSP0 updated on every context switch for ring 3 → ring 0 stack switching
  - IST1 with dedicated 4KB stack for Double Fault (prevents triple-fault)
- **Preemptive Multitasking**:
  - Round-robin scheduler with 50ms time quantum
  - Up to 16 processors, found through the ACPI table MADT. Each has a queue of threads that are ready, and takes from a longer one (`kernel/process/queue.c`); one without work halts, without a clock, and is woken when something becomes ready
  - The kernel runs on all of them: memory, processes, pipes, files, disks and the network have locks of their own, with one order that is checked at each (`include/spinlock.h`). The screen, input, sound, windows and USB are behind a common one (`kernel/smp/lock.c`)
  - `process_wait_on`/`process_wake_all`: pipes, `waitpid` and the filesystem's lock sleep until something has happened
  - Timer-driven (100Hz: the PIT, and each further processor's own timer) preemptive context switching
  - Full register save/restore (15 GPRs + iretq frame) in assembly
  - Up to 256 processes and threads, each with a 16KB kernel stack that takes memory only while it runs
  - Process states: UNUSED, READY, RUNNING, BLOCKED, SLEEPING, TERMINATED
  - Detached background `.aob` jobs using shell `&`
  - `waitpid` exit-status collection and scheduler-backed sleep/wakeup ticks
  - Private user page and private page-table hierarchy cleanup on process reap
- **User Mode (Ring 3)**:
  - User programs execute in ring 3 with hardware-enforced privilege separation
  - Separate user code/data GDT segments with DPL=3
  - Per-process page tables with private CR3 values and private user pages
  - Code and variables of up to 64 MB, a stack of up to 1 MB, a heap of up to 1 GB and up to eight mappings (`ao_mmap`) at random addresses (`kernel/process/areas.c`)
  - A page gets memory at the first touch, by the program or by a system call for it; touching anything else ends the program
  - TSS RSP0 ensures clean ring 3 → ring 0 transitions on interrupts
- **Process Management**:
  - Create, terminate, wait, and list processes
  - Kernel process (PID 0) runs the shell
  - User processes (PID 1+) run AOB executables
  - `ps`, `kill`, `waitpid`, and `reap` shell commands
- **Syscall Interface (int 0x80)**:
  - System call dispatcher with SYS_WRITE, SYS_EXIT, SYS_OPEN, SYS_READ, SYS_CLOSE
  - IDT gate at DPL=3 for user-mode access
  - File descriptor table for user program I/O
- **Version System**: Kernel version tracking with build date
- **Panic System**: Kernel panic handler for fatal errors with colored screen
- **CPU Exception Handling (ISR 0-21)**:
  - All 22 CPU exceptions handled: Division by Zero, Debug, NMI, Breakpoint, Overflow, Bound Range, Invalid Opcode, Device Not Available, Double Fault, Invalid TSS, Segment Not Present, Stack Fault, GPF, Page Fault, x87 FPE, Alignment Check, Machine Check, SIMD FPE, and more
  - A fault in a user program kills only that process; the rest is for faults in the kernel:
  - Blue-screen crash display with full register dump (RAX-R15, CR2, RIP, RFLAGS, CS, SS, RSP)
  - Page Fault details: faulting address, read/write, present/not-present, user/kernel
  - Double Fault uses IST1 dedicated stack for reliability
  - Diagnostics logged to serial console
- **Kernel Logging**:
  - Log levels: INFO, WARN, ERROR, DEBUG
  - Colored output for different log levels
  - Functions: klog(), klog_info(), klog_warn(), klog_error(), klog_debug()
  - Useful for debugging and system monitoring
- **Interrupt Handling**:
  - Interrupt Descriptor Table (IDT) with 256 entries
  - PIC remapping for IRQ handling
  - 22 CPU exception handlers (ISR 0-21) with uniform stack frame
  - Timer interrupt (IRQ0) and keyboard interrupt (IRQ1) support
  - Syscall gate (INT 0x80) with DPL=3 for user programs
  - IST support for critical exception handlers
- **Timer System**:
  - PIT (Programmable Interval Timer) driver
  - System tick counter at 100 Hz
  - Uptime tracking
- **Memory Management**:
  - **UEFI**: `/EFI/BOOT/BOOTX64.EFI` (`bootloader/uefi/`) starts the same kernel from the same disk layout
  - **E820 Memory Map**: BIOS INT 0x15 detection in bootloader, accurate physical RAM layout
  - **Physical Page Frame Allocator (PMM)**: Bitmap-based, as long as the memory needs; all memory is used, devices get theirs below 4 GB
  - **Virtual Memory Manager (VMM)**: 4-level page tables (PML4/PDPT/PD/PT), per-process address spaces, map/unmap 4KB pages, 2MB huge page splitting
  - **Protection** (`kernel/memory/protect.c`): the kernel's code is read-only and nothing else runs (CR0.WP, NX), SMEP and SMAP where the processor has them (the kernel reaches a program's memory only through `copy_from_user`/`copy_to_user` or a short opened window, `include/usercopy.h`), a missing page below each kernel stack
  - **Kernel Heap**: 1 MB heap placed after kernel image (`_kernel_end`), backed by PMM
  - Dynamic memory allocation (kmalloc/kfree)
  - Block-based allocator with automatic merging
  - Memory safety checks (double-free, invalid pointer detection)
- **Enhanced CPUID**:
  - CPU brand string (48-char), vendor, family/model/stepping
  - Feature detection: FPU, SSE, SSE2, SSE3, SSE4.1, SSE4.2, AVX, APIC, NX, Long Mode

### Display
- **VESA graphics**: 32-bit linear framebuffer picked by the bootloader (1920x1080 down to 640x480, chosen in the boot menu; 1024x768 by default), a status bar, `gfx.h` for drawing pixels and text with the BIOS 8x16 font; falls back to the 80x25 VGA text mode
- **UTF-8** (`include/utf8.h`); **Cyrillic**: 64 letters and common signs, drawn to match the BIOS font (graphics modes only)
- **Color Support**: 16 foreground and 16 background colors
- **Hardware Cursor**: Blinking cursor that follows typing in real-time
- **Scrolling**: Automatic screen scrolling when text reaches bottom
- **Terminal Scrollback**: 
  - 1000 lines of history buffer
  - PageUp/PageDown to scroll through previous output
  - Automatic scroll to bottom when typing
  - Color preservation in history
- **Special Characters**: Support for newline, tab, and backspace
- **Serial Console**: COM1 serial port output for debugging (use with `qemu -serial stdio`)

### Desktop (AODE, optional)
- `aode` starts it, `aode exit` leaves it, `aode boot on` starts it at every boot (Esc within a second stays in the shell)
- Windows that move, resize, minimize, fill the screen or half of it, and close; light or dark
- A taskbar with a clock, a calendar and signs for keyboard, network and battery; icons; a start menu with a search for programs and files, also with the Windows key or Ctrl+Esc
- Print Screen saves a picture of the screen; Win+D shows the desktop, Win+L only the clock
- A clipboard: notepad, text fields and the terminal copy and paste (Ctrl+C, Ctrl+X, Ctrl+V)
- A button on the bar for English or Bulgarian letters
- The shell keeps running in a terminal window; "New terminal" in the start menu opens more, each with a shell of its own
- `browser.aob`: web pages as text with links, forms and cookies, HTTPS included (`apps/window/browser/`)
- `files`, `notepad`, `paint`, `settings`, `calculator`, `sheet` (tables), `todo`, `planner`, `clock`, `weather`, `tasks`, and the games `snake`, `mines` and `blocks`; more in `AODE.md` and `AODE_APPS.md`

### Executable Format
- **AOB (Aleksandar Ovcharov's Binary) Format**:
  - Described in `AOB.md`; 72-byte header, checked before anything is loaded (`kernel/aob/format.c`)
  - Runs at any address (version 3), another one at each start
  - Says what the program needs: files, starting programs, the network. Everything else is refused
  - Magic number validation: `0x00424F41` ("AOB\0")
  - Program metadata: name, version, entry point, code size
  - Direct execution from shell by typing filename
  - Example: `hello` or `hello.aob` runs the program, from the current folder or `/bin`

### Storage
- FAT long file names, read and written, with Cyrillic letters too
- **Filesystem Abstraction Layer**:
  - Generic filesystem interface (`fs_init()`, `fs_create()`, `fs_read()`, `fs_delete()`, `fs_list()`)
  - Decouples applications from filesystem implementations
  - Automatic filesystem detection
  - Clean architecture for multiple filesystem support
- **FAT Filesystems**:
  - Full read/write support for FAT12, FAT16, and FAT32-formatted disks
  - BPB and data-cluster-count based type detection
  - FAT12 packed 12-bit entries, FAT16 entries, and masked FAT32 entries
  - FAT32 cluster-chain root directories and FSInfo free-space maintenance
  - **Complete subdirectory support** - create and navigate directory trees
  - Boot sector and BPB parsing
  - FAT table and cluster chain navigation
  - Directory cluster reading and writing
  - File listing, reading, and writing in any directory
  - Multi-cluster file support in the driver; shell buffers currently cap most commands at 16KB
  - Cluster chain allocation and traversal
  - Cluster deletion and deterministic reuse of freed clusters
  - Directory growth across multiple clusters (tested with 96 entries)
  - Corrupt-chain rejection for cycles, premature EOC, bad markers, and out-of-range clusters
  - Persistent storage support
  - Create, delete, and update files/directories anywhere in filesystem
- **ATA PIO Driver**: Primary ATA controller support
  - Read/write sectors using PIO mode
  - LBA28 addressing (up to 128GB disks)
  - Waits up to 10 seconds of real time for a slow disk, then gives up; other programs run meanwhile (`kernel/drivers/storage/pause.c`)
  - Up to 64 KB in one command, 16 sectors after each wait
  - Error detection and status checking
  - Graceful fallback when no disk is attached
- **IOMMU**: Intel VT-d (`kernel/drivers/iommu/`), found through the ACPI table DMAR; every device with a driver has page tables of its own, `dma_alloc` gives it memory and `dma_free` takes it back
- **eMMC**: the storage of small laptops, behind an SDHCI controller, with DMA (`kernel/drivers/storage/mmc.c`)
- **NVMe**: the SSD of newer computers (`kernel/drivers/storage/nvme.c`), also with an IOMMU before it. AO OS starts from it on a BIOS and on UEFI
- **SATA**: disks behind an AHCI controller (`kernel/drivers/storage/ahci.c`), also with an IOMMU before it and to start from
- **MSI and MSI-X**: a driver asks for an interrupt with `pci_interrupt()`; NVMe and SATA disks say so when they are done
- **GPT**: reads the table or, if it is damaged, its copy; makes one, or adds a partition to one that is whole (`kernel/drivers/storage/gpt.c`)
- **Clock**: the PIT, or the processor's own APIC timer when the PIT does not tick (`kernel/arch/x86_64/apic.c`)
- **USB**: up to 4 xHCI controllers, hubs, devices that come and go while running (`kernel/drivers/usb/`)
  - Sticks and disks (bulk-only transport, SCSI) with FAT12/16/32, alone or in a partition (MBR or GPT), at `/usb`, `/usb2`, `/usb3`
  - The same with ext4 from Linux, journal included, and ext2 and ext3 for reading (`kernel/fs/ext4/`, `documentation/EXT4.md`)
  - AO OS starts from a stick, keeps its files there, and installs to it
- **RAM Filesystem (ramfs)**:
  - In-memory filesystem (data is lost on reboot)
  - Maximum of 64 files and folders; also mounted at `/tmp`
  - Maximum file size: 256 KiB
  - Maximum filename length: 31 characters + null terminator
  - Supports basic operations: create, write, read, list, delete
  - Automatic null terminator for text files
  - Fallback when no disk filesystem detected
- **System folders** (`kernel/fs/system.c`): `/bin`, `/etc`, `/user` and `/tmp`, made at the first start, renewed with a new version, and protected
- **VFS Mount Table**:
  - Longest-prefix path dispatch for mounted filesystem backends
  - Root mount at `/`
  - `/proc` process pseudo-filesystem with `/proc/processes` and `/proc/cpus` (for how many clock ticks each processor was busy, and what it runs)
  - `/dev` device pseudo-filesystem with `/dev/null`, `/dev/zero` and `/dev/random`
  - Shell `mount`, `umount`, and `mounts` commands
  - The current directory can be in any mounted filesystem that has folders
- **PCI + Network Bootstrap**:
  - PCI configuration-space scan using ports `0xCF8/0xCFC`
  - Ethernet-class device detection
  - NE2000 (`10ec:8029`) and virtio-net (`1af4:*`) recognition
  - `netstat` shell command for stack/device status
  - NE2000-compatible packet transmit and IRQ-driven receive path
  - ARP cache with expiry/retry, ARP request/reply handling, IPv4 dispatch, and ICMP echo request/reply handling
  - IPv4 and ICMP checksum validation plus packet-drop diagnostics
  - `ping <host|address>` sends ARP as needed, sends ICMP echo, and reports reply/timeout
  - Basic UDP receive dispatch plus `udp-send` and `udp-listen` test tools
  - `/proc/net/arp`, `/proc/net/dev`, and `/proc/net/udp` expose network observability
  - NE2000 and virtio-net drivers, DHCP, DNS, IPv4 routing through the gateway
  - IPv6: link-local and global addresses with the check that they are free (NDP, SLAAC), router and DNS server from router advertisements, ICMPv6 echo and errors, MLDv2 reports, extension headers; TCP, UDP, DNS (AAAA), HTTP, HTTPS and the system calls work over it
  - A name with both kinds of address: IPv6 goes first if the computer has a global address, and if one does not answer the other is tried
  - TCP with sliding window and congestion control; HTTP/1.1 client
  - HTTPS: TLS 1.3 and 1.2 with certificate verification and session resumption (see the README for limits)
  - TCP server side; TCP, UDP and TLS system calls for user programs (`examples/httpd.c`, `examples/fetch.c`), with poll, calls that do not wait, and timeouts
  - Firewall: ordered rules by direction, protocol, port and address, for new connections, datagrams and pings; answers are let in
  - Settings: a fixed IPv4 address, DNS server, IPv6 on or off, kept in `/etc/network.cfg`

### Input
- **Keyboard Driver**: PS/2 keyboard with interrupt-driven input (IRQ1)
  - IRQ1 handler in assembly with proper register save/restore and PIC EOI
  - 256-byte ring buffer for non-blocking input
  - `hlt`-based wait loops for power-efficient key waiting
  - No busy-wait polling of port 0x60
- **USB keyboards and mice** (boot protocol), with key repeat; they work next to PS/2 ones
- **Shift Key**: Proper handling of shift key for uppercase and symbols
- **Ctrl Key**: Ctrl+key combinations (e.g., Ctrl+S in editor)
- **Arrow Keys**: Detection of arrow keys for navigation
- **Extended Keys**: PageUp, PageDown for scrollback; Home, End, Delete
- **Scancode Translation**: ASCII conversion from keyboard scancodes
- **Bulgarian Keyboard**: the traditional phonetic layout; Alt+Shift or `keyb bg` / `keyb en`

### Shell/Terminal
- **Interactive Shell**: Command-line interface with prompt
- **Command Parsing**: Parse commands and arguments with flag support
- **Command History**: Navigate through last 10 commands with Up/Down arrows
- **Line Editing**: Left/Right, Home and End move in the line, Delete and Backspace; Tab completes commands, programs, files and folders
- **Colored Prompt**: Green prompt for better visibility
- **Error Handling**: Red error messages for invalid commands
- **Command Buffer**: 256-character command buffer
- **Visual Feedback**: Blinking cursor shows typing position

### Commands

#### Information Commands
- **help**: Display all available commands with descriptions
- **about**: Show OS information with colored output
- **kernel**: Display kernel version information (supports -v and --version flags)
- **sysinfo**: Display system information (CPU vendor, RAM, uptime, OS version)
- **lsusb**: List the USB devices with their numbers, speed and kind
- **lspci**: List the devices on PCI with their numbers, kind and driver
- **volume**: Show or set how loud it is, 0 to 100
- **diskinfo**: Display ATA disk controller status and configuration
- **sconsole**: Display serial console status (use `sconsole --status`)
- **mem**: Display memory usage statistics (total, used, free)
- **uptime**: Display system uptime in human-readable format

#### Display Commands
- **clear**: Clear the screen
- **echo**: Print text to the screen
- **keyb**: English or Bulgarian letters (usage: `keyb [en|bg]`)
- **color**: Change text foreground color (16 colors available)

#### Filesystem Commands
- **user**, **passwd**, **logout**, **whoami**: Several users with passwords, on ext4 (`kernel/user/`, `documentation/EXT4.md`)
- **stat**, **chmod**, **chown**: The owner of a file, and who may read and write it
- **ls**: List all files and directories in filesystem
  - Files shown with size in bytes
  - Directories shown with blue [DIR] marker
- **cat**: Display file contents (usage: `cat <filename>`)
- **edit**: Enhanced text editor (usage: `edit <filename>`)
  - Live status bar with cursor position (line:column)
  - Character counter (current/max buffer usage)
  - Save indicator - shows "SAVED" when file is saved
  - Ctrl+S to save without exiting
  - ESC to save and exit
  - The cursor goes anywhere: arrows, Home, End, PageUp, PageDown; Backspace and Delete
  - A line longer than the screen goes on in the next row
  - Real-time position tracking
  - Files up to 256 KB; UTF-8 files stay UTF-8
- **write**: Create or modify files (usage: `write <filename> <content>`)
- **rm**: Remove files (usage: `rm <filename>`)
- **touch**: Create empty files (usage: `touch <filename>`)
- **mkdir**: Create directory in current location (usage: `mkdir <dirname>`)
  - Works in root and subdirectories
  - Creates nested directory structures
- **rmdir**: Remove directory (usage: `rmdir <dirname>`)
  - Removes empty directories and frees their cluster chains
- **cd**: Navigate directory tree (usage: `cd <dirname>`)
  - `cd /` - Go to root directory
  - `cd ..` - Go to parent directory
  - `cd dirname` - Enter subdirectory
  - Full directory tree navigation
- **pwd**: Print working directory path

#### System Commands
- **install**: Install AO OS to disk (with confirmation prompt)
  - Installs on the disk or USB stick AO OS started from, or on the computer's eMMC, NVMe or SATA drive if asked to, all of it or only its free space, and leaves the others alone
  - Offers FAT12, FAT16, FAT32 and ext4 formatting; with ext4 a small FAT volume for UEFI is in front of it (`/boot`)
  - Preserves the bootloader and raw kernel in a 2048-sector FAT reserved area
  - Creates valid BPB/EBPB metadata, mirrored FATs, roots, FAT32 FSInfo, and welcome files
  - Interactive y/n confirmation
- **reboot**: Restart the computer the way the firmware's tables say, else with the keyboard controller
- **shutdown**: Switch the computer off using ACPI, with the registers and values that the firmware's tables give

### Code Organization
- **Modular Structure**: Separated into logical components
  - Drivers organized by subsystem: display/, input/, storage/, serial/, time/
  - Display split into the screen (vga.c text mode, fb.c framebuffer) and the terminal buffer (terminal.c)
  - Keyboard split into IRQ handler (keyboard.c) and scancode tables (scancode.c)
  - Filesystem: fs/, Memory management: memory/, Process management: process/
  - Libraries (String utilities), Shell (Command parsing and execution)
  - System (Hardware control, Panic handler)
- **Header Files**: Public API in include/, internal headers within driver subdirectories
- **Build System**: Automated build with Makefile, auto-generated header dependencies (-MMD -MP)
- **FAT Test Harness**: File-backed mock ATA tests around the production FAT driver
  - 2 MiB FAT12, 32 MiB FAT16, and 128 MiB FAT32 boundary images
  - Multi-cluster I/O, delete/reuse, 96-entry directories, and corruption cases
  - Clean/corrupt cross-checking with `fsck-ao` (images formatted by `mkfs-ao`)
- **Error Handling**: Kernel panic system for fatal errors

## Planned Features

### Short Term
- [ ] Shell redirection (`>`, `<`)
- [ ] Shell scripting / batch files
- [ ] Better packet timeout tuning and interrupt diagnostics

### Medium Term
- [ ] Several terminals without the desktop
- [ ] DMA for ATA disks
- [ ] Persistent multi-disk mount configuration

### Long Term
- [ ] Shared memory
- [ ] EXT2 or another second on-disk filesystem backend

## Technical Specifications

- **Architecture**: x86-64 (64-bit long mode)
- **Boot Protocol**: Custom 2-stage bootloader (no GRUB)
- **Display**: VESA framebuffer (32 bpp), VGA Text Mode 3 (80x25) as fallback
- **Input**: PS/2 mouse and keyboard (IRQ1 interrupt-driven, Port 0x60/0x64), USB mouse and keyboard
- **Language**: C (kernel) and Assembly (bootloader, interrupts, GDT)
- **Compiler**: GCC cross-compiler (x86_64-elf-gcc)
- **Assembler**: NASM
- **Linker**: GNU LD (via GCC)
- **Bootloader**: Custom 2-stage (stage1 MBR + stage2 mode switching)

## Hardware Requirements

- **Minimum**:
  - x86-64 compatible CPU (64-bit long mode support)
  - 32 MB RAM
  - VGA-compatible display
  - PS/2 or USB keyboard

- **Recommended** (for virtual machines):
  - 64 MB RAM
  - QEMU (qemu-system-x86_64), VirtualBox, or VMware
