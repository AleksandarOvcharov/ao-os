# AO OS - Aleksandar Ovcharov's Operating System

A 64-bit x86-64 operating system written in C and Assembly with a custom bootloader and terminal-based interface.

## Features

- **Custom 2-Stage Bootloader**: No GRUB dependency, boots directly into 64-bit long mode with E820 memory detection
- **64-bit Long Mode**: Full x86-64 kernel with proper GDT, TSS, and 4-level paging
- **Memory Management**: E820 memory map, bitmap PMM (up to 4 GB), VMM with 4-level page tables
- **Process Management**: Process creation, background user jobs, round-robin scheduler, preemptive context switching
- **User Mode (Ring 3)**: User programs run in ring 3 with kernel/user separation via GDT and page tables
- **CPU Exception Handling**: All 22 CPU exceptions (ISR 0-21); a faulting user program is killed, a kernel fault shows a blue-screen register dump
- **Enhanced CPUID**: Brand string, feature flags (SSE, AVX, NX...), family/model/stepping
- **VESA graphics**: 1024x768 framebuffer text (128x48 cells, 16 colors, BIOS font), 80x25 VGA text mode when the BIOS has no such mode; 1000-line scrollback (PageUp/PageDown)
- **Interrupt-Driven Keyboard**: PS/2 keyboard via IRQ1 with ring buffer (no polling)
- **FAT12/FAT16/FAT32 Filesystems**: Auto-detected, persistent read/write storage with subdirectory support
- **AOB executables**: the only program format, written in C against `include/ao.h` (files, heap, network, graphics and mouse system calls)
- **Per-Process Page Tables**: User processes run with private CR3 address spaces and isolated user pages
- **VFS + Block Cache**: FAT/RAMFS are mounted through a VFS mount table with cached sector I/O for FAT
- **PCI + Networking**: PCI scan, IRQ-driven NE2000 and virtio-net drivers, DHCP with lease renewal, ARP, IPv4 routing via gateway, ICMP ping, UDP, DNS resolver, TCP with a sliding window, congestion control and fast retransmit, and an HTTP/1.1 client (`wget`) that reaches the real internet through QEMU user-mode networking
- **HTTPS**: an own TLS 1.3 client with certificate verification (X25519, ChaCha20-Poly1305 / AES-128-GCM, RSA and ECDSA signatures, built-in root authorities) - see *TLS* below
- **40+ Shell Commands**: File operations, directory navigation, text editor, system tools, process management (`ps`, `kill`)
- **Interactive Shell**: Command history, line editing, Tab completion, colored prompts, working directory display
- Serial console output for debugging (COM1)

## Requirements

- NASM (Netwide Assembler)
- GCC cross-compiler (`x86_64-elf-gcc`)
- GNU Make
- QEMU (for testing)
- A host C compiler (`gcc`/`cc`) for `make test-fat` / `make test-net` / `make test-tls` (the last one also needs `openssl` and Python); AO OS builds its own FAT formatter and checker (`tools/mkfs-ao.c`, `tools/fsck-ao.c`), so dosfstools is not needed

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
make test-net # Host unit tests for checksums, DNS, HTTP, DHCP and TCP
make test-tls # Crypto test vectors and TLS handshakes against openssl
make test-ramfs # RAM filesystem unit tests
make test-kernel test-aode # Paths, strings and memory; the desktop's windows, menu, taskbar and settings
make test-qemu-aode # Uses the desktop with mouse and keyboard in QEMU
make clean    # Clean build files
```

The installer offers FAT12, FAT16, and FAT32. FAT16 is the default recommendation;
FAT32 requires a disk large enough to contain at least 65,525 data clusters. The
development image is 64 MiB so every installer option produces a valid FAT type.
The first 2048 sectors (1 MiB) are reserved for the AO bootloader and raw kernel, allowing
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
├── bootloader/          # Custom 2-stage bootloader
│   ├── stage1.asm       #   MBR (512 bytes)
│   ├── stage2.asm       #   entry point of stage 2
│   └── stage2/          #   video, boot menu, disk loading, mode switch
├── boot/                # Kernel entry (boot.asm), GDT, interrupt stubs
│   └── interrupt/       #   exceptions, IRQs, system call entry
├── kernel/
│   ├── core/            # Start-up, kernel log, panic, version, power
│   ├── arch/x86_64/     # CPUID, GDT/TSS, IDT, exception handler
│   ├── memory/          # Physical and virtual memory, kernel heap
│   ├── process/         # Process table, creation, lifecycle, scheduler
│   ├── syscall/         # System call dispatch and handlers
│   ├── ipc/             # Pipes
│   ├── fs/              # VFS, FAT12/16/32 (fat/), RAM fs, /proc and /dev
│   ├── drivers/         # display, input, storage, pci, serial, time, net
│   ├── net/             # core, link, ip, transport (udp, tcp/), dhcp, dns,
│   │                    # http/, tls/
│   ├── crypto/          # Hashes, HKDF, AEAD ciphers, X25519, RSA, ECDSA
│   ├── shell/           # core/ (line editing, dispatch, pipes) and commands/
│   ├── aob/             # AOB loader
│   ├── editor/          # Text editor
│   ├── installer/       # OS installer
│   └── lib/             # String and memory functions
├── include/             # Headers
├── documentation/
├── tools/               # FAT formatter/checker, root certificate generator
│   └── tests/           # Host tests and hostile user programs
├── linker.ld            # Kernel at 1 MiB
└── Makefile
```

## TLS

`wget https://...` speaks TLS 1.3 and TLS 1.2, with ephemeral key exchange
(X25519 or P-256; TLS 1.2 also P-384) and AES-GCM or ChaCha20-Poly1305. The server's
certificate must chain to one of the roots in `kernel/net/tls/roots.c`, match the
host name and be valid at the time the CMOS clock shows (read as UTC).
Regenerate the roots from Mozilla's bundle with:

```bash
python tools/gen-roots.py /path/to/ca-bundle.crt
```

Know its limits before trusting it with anything that matters:

- It is written for this project and has not been audited.
- Servers older than TLS 1.2, or offering only CBC cipher suites or RSA key
  exchange, are refused. So is a TLS 1.3 server that accepts only P-384.
- Revocation is not checked, and certificates with name constraints are refused.
- Random numbers come from `RDSEED`/`RDRAND` where the CPU has them, timing
  jitter and interrupt timing, through a ChaCha20 generator. Without a hardware
  generator (QEMU's default CPU) their strength rests on that timing; if the
  clock shows no jitter at all, HTTPS is refused.
- Up to 4 connections, shared by `wget` and programs; handshakes take turns. No
  session resumption or client certificates.

## Network programs

User programs reach the network through the socket calls in `include/ao.h`:
TCP (`ao_resolve`, `ao_connect`, `ao_listen`, `ao_accept`, `ao_send`,
`ao_recv`, `ao_sockclose`), UDP (`ao_udp_open`, `ao_sendto`, `ao_recvfrom`) and
TLS (`ao_tls_connect`, whose socket works with `ao_send` and `ao_recv`).
Programs are C files built into `.aob` files (`make host-tools` once, then):

```bash
make -C examples
```

Programs that every installation gets are in `apps/` (`fm.aob`, `more.aob`, `grep.aob`, `sort.aob`, `head.aob`, `tail.aob`, `wc.aob`, `find.aob`, `snake.aob`, `paint.aob`): the installer copies them to the new disk, and a live system has them in RAM. To add one, put a `.c` file there.

The network examples in `examples/` (copy their `.aob` files to a disk AO OS can read):

- `httpd.aob &` serves a built-in page and the files of the current drive on
  port 80; stop it with `kill <pid>`.
- `fetch.aob example.com` prints what an HTTP server answers; `fetch.aob
  example.com 443` does the same over HTTPS.
- `udpecho.aob &` returns every UDP datagram sent to port 7.

To reach the server from the host in QEMU, forward a port by adding
`hostfwd=tcp:127.0.0.1:8080-:80` to `-netdev user,id=n0`, then open
`http://127.0.0.1:8080/`.

At most 8 TCP connections, 4 listening ports, 8 UDP sockets and 4 TLS
connections exist at once, shared with the kernel.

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
- `aode` - Start the desktop; `aode exit` leaves it, `aode boot on` or `off` sets whether it starts at boot
- `install` - Reinstall AO OS using FAT12, FAT16, or FAT32
- `*.aob` - Run an AOB program; append `&` for background execution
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
- **User processes (PID 1+)** execute AOB programs in ring 3 (user mode)
- **Round-robin scheduler** with 50ms time quantum, driven by PIT timer at 100Hz
- **Background jobs**: `.aob` programs can run detached with `&`, allowing multiple isolated user processes to share CPU time
- **waitpid/sleep**: user programs can wait for child process exit and sleep on scheduler wakeup ticks
- **Context switching** saves/restores all 15 GPRs + CPU interrupt frame (RIP, CS, RFLAGS, RSP, SS)
- **TSS** provides RSP0 for automatic ring 3 -> ring 0 stack switching on interrupts
- **Syscall interface** via `int 0x80` allows user programs to request kernel services, TCP, UDP and TLS sockets included

## Limitations

- Programs start children (`ao_spawn`) and wait for them; there are no
  process groups, and Ctrl+C does not reach a shell pipeline. A child of a piped
  program writes to the terminal, not into the pipe
- FAT long names are ASCII; a name that fits 8.3 is stored upper case. No permissions
- VFS has mount/umount commands, `/proc`, and `/dev`, but lacks per-mount CWD tracking and persistent multi-disk mount configuration
- Networking is IPv4 only, one network card; UDP datagrams are limited to one Ethernet frame (1472 bytes; no IP fragments)
- Programs are position-dependent flat images linked at 0x200000 (no relocation or dynamic linking); there is no ELF support, by design
- Inter-process communication is limited to pipes: one `|` per line, from a program or a printing command (`cat`, `ls`, ...) into a program
- Signals: SIGINT (Ctrl+C), SIGKILL, SIGTERM, SIGUSR1/2 and SIGCHLD. Handlers run
  one at a time; `ao_sleep_ticks`, `ao_waitpid` and `ao_accept` return early for
  them, other blocking calls finish first

## Roadmap

- [ ] More complete UDP sockets and multi-listener dispatch
- [ ] Better packet timeout tuning and interrupt diagnostics
- [ ] Multiple physical block-device mounting under `/mnt`
- [ ] FAT write optimizations
- [ ] Shared memory
- [ ] Certificate revocation checks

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
