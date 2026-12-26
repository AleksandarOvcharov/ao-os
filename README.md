# AO OS - Aleksandar Ovcharov's Operating System

A 64-bit x86-64 operating system written in C and Assembly with a custom bootloader and terminal-based interface.

## Features

- **Custom 2-Stage Bootloader**: No GRUB dependency, boots directly into 64-bit long mode with E820 memory detection
- **64-bit Long Mode**: Full x86-64 kernel with proper GDT, TSS, and 4-level paging
- **Memory Management**: programs get memory when they touch it, at random addresses, and can map files; the kernel's code is read-only and its data does not run
- **Process Management**: up to 256 processes and threads, background user jobs, preemptive scheduler with a queue for each of up to 16 processors
- **User Mode (Ring 3)**: User programs run in ring 3 with kernel/user separation via GDT and page tables
- **CPU Exception Handling**: All 22 CPU exceptions (ISR 0-21); a faulting user program is killed, a kernel fault shows a blue-screen register dump
- **Enhanced CPUID**: Brand string, feature flags (SSE, AVX, NX...), family/model/stepping
- **VESA graphics**: 1024x768 framebuffer text (128x48 cells, 16 colors, BIOS font), 80x25 VGA text mode when the BIOS has no such mode; 1000-line scrollback (PageUp/PageDown)
- **Interrupt-Driven Keyboard**: PS/2 keyboard via IRQ1 with ring buffer (no polling)
- **System folders**: `/bin`, `/etc`, `/dev`, `/proc`, `/tmp`, `/usb` and `/user` (see *Folders* below); system files cannot be deleted by mistake
- **UEFI and laptops**: `make usb` builds an image that starts on a BIOS and on UEFI; eMMC, NVMe and SATA storage; a clock without the old PIT (see *Laptops*)
- **IOMMU** (Intel VT-d): a device reaches only the memory its driver gives it, and nothing without a driver; `sysinfo` shows whether it is on and what it has stopped
- **Sound**: Intel HD Audio, several programs at once, `play` for `.wav` files
- **USB**: keyboards, mice, hubs, and sticks and disks that show up at `/usb` when plugged in (`lsusb`); needs a USB 3 (xHCI) controller
- **FAT12/FAT16/FAT32 Filesystems**: Auto-detected, persistent read/write storage with subdirectories and long file names
- **ext4**: AO OS can be installed on it, and Linux disks on USB, with the journal; ext2 and ext3 for reading (`documentation/EXT4.md`)
- **AODE, an optional desktop**: windows, icons, a taskbar, a start menu with a search and a clipboard, with a file manager, a text editor, a drawing program, tables, a planner, the weather, games and more (`aode` starts it)
- **A web browser**: pages as text with links, forms and cookies, over HTTPS (`browser`, or its icon on the desktop); no pictures or scripts
- **Users** with passwords, and files with owners and permissions, when AO OS is on ext4: `user add <name>`
- **Several terminals** on the desktop, each with its own shell, history, folder and running program
- **UTF-8** everywhere: names, commands, files and system calls. The font has Latin and Cyrillic letters; a Bulgarian phonetic keyboard with Alt+Shift
- **AOB executables**: the only program format, written in C against `include/ao.h` (files, heap, network, graphics and mouse system calls); each says what it needs and may do nothing else
- **Per-Process Page Tables**: User processes run with private CR3 address spaces and isolated user pages
- **VFS + Block Cache**: FAT/RAMFS are mounted through a VFS mount table with cached sector I/O for FAT
- **PCI + Networking**: PCI scan, IRQ-driven NE2000 and virtio-net drivers, DHCP with lease renewal, ARP, IPv4 routing via gateway, IPv6 with addresses from the router, ICMP ping, UDP, DNS resolver, TCP with a sliding window, congestion control and fast retransmit, and an HTTP/1.1 client (`wget`) that reaches the real internet through QEMU user-mode networking
- **HTTPS**: an own TLS 1.3 and 1.2 client with certificate verification and session resumption (X25519, ChaCha20-Poly1305 / AES-128-GCM, RSA and ECDSA signatures, built-in root authorities) - see *TLS* below
- **61 Shell Commands**: File operations, directory navigation, text editor, system tools, process management (`ps`, `kill`)
- **Interactive Shell**: Command history, line editing, Tab completion, colored prompts, working directory display
- Serial console output for debugging (COM1)

## Requirements

- NASM (Netwide Assembler)
- GCC cross-compiler (`x86_64-elf-gcc`)
- GNU Make
- QEMU (for testing)
- A host C compiler (`gcc`/`cc`) for `make test-fat` / `make test-net` / `make test-tls` (the last one also needs `openssl` and Python); AO OS builds its own FAT formatter and checker (`tools/mkfs/`, `tools/fsck-ao.c`), so dosfstools is not needed
- `e2fsprogs` for `make test-ext4`, `make test-qemu-usb` and `make test-qemu-uefi`

## Building and Running

### Prerequisites

- `x86_64-elf-gcc` cross-compiler
- `nasm` assembler
- `qemu-system-x86_64` for testing
- Nothing extra for `make test-fat` (it uses `tools/mkfs/` and `tools/fsck-ao.c`; set `MKFS_FAT` / `FSCK_FAT` to cross-check with dosfstools)

### Build Commands

```bash
make          # Build the OS
make run      # Run in QEMU (with serial console output)
make run-disk # Run with a second FAT12 floppy disk
make -j8 test-quick # While working on something: all tests for this computer, and one start in QEMU with 4 processors at work; about a minute
make test-fat # FAT12/16/32 boundary, multi-cluster, reuse and corruption tests
make test-ext4 # ext2/3/4 images made by Linux, intact and damaged
make test-net # Host unit tests for checksums, DNS, HTTP, DHCP, TCP, IPv6, the firewall and the settings, also with damaged input
make test-tls # Crypto test vectors and TLS handshakes against openssl
make test-ramfs # RAM filesystem unit tests
make test-kernel test-aode # Paths, strings and memory; the desktop's windows, menu, taskbar and settings
make test-browser         # The browser's addresses, pages and search results
make test-apps            # What the programs work out: sums, tables, pictures, days, games
make test-qemu-disk # Large files on each kind of disk, how fast, and whether others can work meanwhile, in QEMU
make test-qemu-net # IPv6, many connections at once, the firewall and the settings, in QEMU
make test-qemu-hardware # Switching off and restarting, which driver has what, and sound, in QEMU
make test-qemu # File, memory and process calls, UTF-8 files and a slow disk, in QEMU
make test-qemu-aode # Uses the desktop with mouse and keyboard in QEMU
make test-qemu-usb # USB keyboard, mouse, sticks and hubs in QEMU, and starting from a stick
make test-qemu-smp # 1, 2, 4 and 8 processors in QEMU, and everything at once on them
make test-qemu-big # 1 to 8 GB of memory in QEMU; needs 6 GB free
make test-qemu-memory # The memory of programs and of the kernel in QEMU
make test-qemu-process # Threads, pipes and the C library in QEMU
make clean    # Clean build files
```

The installer offers FAT12, FAT16, FAT32 and ext4. ext4 survives a power cut and needs 32 MB (`documentation/EXT4.md`). FAT16 is the default recommendation;
FAT32 requires a disk large enough to contain at least 65,525 data clusters. The
development image is 64 MiB so every installer option produces a valid volume.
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
│   ├── stage2/          #   video, boot menu, disk loading, mode switch
│   └── uefi/            #   BOOTX64.EFI, the loader for UEFI
├── boot/                # Kernel entry (boot.asm), GDT, interrupt stubs
│   └── interrupt/       #   exceptions, IRQs, system call entry
├── kernel/
│   ├── core/            # Start-up, kernel log, panic, version, power
│   ├── arch/x86_64/     # CPUID, GDT/TSS, IDT, exception handler
│   ├── memory/          # Physical and virtual memory, kernel heap
│   ├── process/         # Process table, creation, lifecycle, scheduler
│   ├── thread/          # Threads of programs, waiting for a word in memory
│   ├── handle/          # What a program has open: files, pipes, the terminal
│   ├── sync/            # The mutex of the kernel
│   ├── smp/             # Several processors: starting them, the locks between them
│   ├── syscall/         # System call dispatch and handlers
│   ├── ipc/             # Pipes, shared memory
│   ├── user/            # Users, passwords, logging in
│   ├── fs/              # VFS, FAT12/16/32 (fat/), ext4, RAM fs, /proc and /dev, system files (system.c)
│   ├── drivers/         # display, input, storage, usb, pci, iommu, serial, time, net
│   ├── net/             # core, link, ip, transport (udp, tcp/), dhcp, dns,
│   │                    # http/, tls/, firewall/, config/
│   ├── crypto/          # Hashes, HKDF, AEAD ciphers, X25519, RSA, ECDSA
│   ├── shell/           # core/ (line editing, dispatch, pipes) and commands/
│   ├── aob/             # AOB loader
│   ├── aode/            # The desktop: core, draw, wm, desktop, programs
│   ├── editor/          # Text editor
│   ├── installer/       # OS installer
│   └── lib/             # String and memory functions
├── apps/                # Programs that every installation gets
│   ├── terminal/        #   find, fm, grep, head, more, service, sort, tail, wc
│   └── window/          #   calculator, clock, planner, settings, snake, tasks, todo, and
│       ├── blocks/, files/, mines/, paint/, sheet/, weather/
│       ├── notepad/     #   the text editor
│       └── browser/     #   the browser: page/ (HTML to text), net/ (addresses, cookies, HTTP)
├── examples/            # Network programs
├── include/             # Headers; programs use ao.h (ao/), and aoui.h (aoui/) for windows
├── lib/                 # The C library of programs: main(), printf, malloc, strings
├── documentation/
├── tools/               # FAT formatter/checker, root certificate generator
│   └── tests/           # Host tests and hostile user programs
├── linker.ld            # Kernel at 1 MiB
└── Makefile
```

## Laptops

Laptops since about 2016 have no BIOS. `make usb` builds `ao-os-usb.img`, which starts on them and on older computers:

1. Write the image to a USB stick as it is (Rufus in its DD mode, balenaEtcher, or `dd`). This erases the stick.
2. Switch Secure Boot off in the firmware's settings: the loader is not signed.
3. Choose the stick in the firmware's boot menu.

AO OS runs from the stick and leaves the laptop's own storage alone. `install` offers the internal eMMC or NVMe drive as another choice;
that **erases Windows**, all of it. On a computer started by UEFI it also offers the free space of such a drive, if its GPT has
64 MB or more in one piece: AO OS gets a partition of its own and the others stay. Make the free space in the other system first,
and have a copy of your files. Which system starts is then chosen in the firmware's boot menu.

It was made for the Geo GeoBook 2e (Celeron N3450, 4 GB, 64 GB eMMC, 1366x768), but has only been tried in QEMU:

| Part | State |
|------|-------|
| UEFI start, the screen's own resolution | works in QEMU |
| Clock without a PIT | works in QEMU |
| eMMC | works in QEMU |
| NVMe drive (other laptops) | works in QEMU |
| SATA disk (AHCI) | works in QEMU |
| USB keyboard, mouse, sticks | works in QEMU (xHCI) |
| Built-in keyboard | only if the laptop presents it as PS/2 |
| Touchpad (probably SYNA3602, on I2C) | no driver: use a USB mouse |
| Sound | only if it is HD Audio; many laptops of this kind have it on I2S, which has no driver |
| Wi-Fi (probably Realtek RTL8821CE), Bluetooth, battery, sleep | no drivers |
| `shutdown` | switches off as the firmware says (ACPI): works in QEMU |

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
- Up to 16 connections, shared by `wget` and programs. No client certificates.
- A second connection to the same host and port resumes the session with a ticket
  (TLS 1.3 with new ECDH keys, TLS 1.2 with extended master secret), without early
  data. Every program has its own sessions, in memory only; they end with it, and
  after 7 days at most the certificate is checked again.

## Network programs

User programs reach the network through the socket calls in `include/ao.h`:
TCP (`ao_connect_host`, `ao_listen`, `ao_accept`, `ao_send`,
`ao_recv`, `ao_sockclose`), UDP (`ao_udp_open`, `ao_lookup`, `ao_send_to`, `ao_recv_from`) and
TLS (`ao_tls_connect`, whose socket works with `ao_send` and `ao_recv`). These
work over IPv6 and IPv4 alike; `ao_resolve`, `ao_connect`, `ao_sendto` and
`ao_recvfrom` know only IPv4 addresses.

Who knows sockets from elsewhere finds these instead:

| POSIX | AO OS |
|---|---|
| `getaddrinfo` | `ao_lookup` |
| `socket` + `connect` | `ao_connect_host`, or `ao_connect_start` that does not wait |
| `socket` + `bind` + `listen` | `ao_listen` |
| `socket` + `bind` for UDP | `ao_udp_open` |
| `accept`, `send`, `recv`, `sendto`, `recvfrom`, `close` | `ao_accept`, `ao_send`, `ao_recv`, `ao_send_to`, `ao_recv_from`, `ao_sockclose` |
| `poll`, `select` | `ao_poll` |
| `O_NONBLOCK` | `ao_nonblocking` |
| `SO_RCVTIMEO`, `SO_SNDTIMEO` | `ao_sock_option` with `AO_RECV_TIMEOUT`, `AO_SEND_TIMEOUT` |

Socket numbers are not file handles: `ao_read` and `ao_close` do not take them. By default `ao_recv` waits 10 s
and `ao_send` until the other side has everything. A program with several connections calls `ao_nonblocking` on
each and lets `ao_poll` wait for all of them, as `examples/httpd.c` does. Sending over TLS always waits.

Programs are C files built into `.aob` files (`make host-tools` once, then):

```bash
make -C examples
```

Programs that every installation gets are in `apps/` (`browser.aob`, `files.aob`, `notepad.aob`, `settings.aob`, `fm.aob`, `more.aob`, `grep.aob`, `sort.aob`, `head.aob`, `play.aob`, `tail.aob`, `wc.aob`, `find.aob`, `service.aob`, `snake.aob`, `paint.aob`, `calculator.aob`, `clock.aob`, `tasks.aob`, `todo.aob`, `planner.aob`, `sheet.aob`, `weather.aob`, `mines.aob`, `blocks.aob`): the installer copies them to the new disk, and a live system has them in RAM. To add one, put a `.c` file in `apps/terminal/` or `apps/window/`, or a folder with a `main.c` if it has several; `documentation/AODE_APPS.md` shows how to give it a window.

The network examples in `examples/` (copy their `.aob` files to a disk AO OS can read):

- `httpd.aob &` serves a built-in page and the files of the current drive on
  port 80, to up to 8 visitors at once; stop it with `kill <pid>`.
- `fetch.aob example.com` prints what an HTTP server answers; `fetch.aob
  example.com 443` does the same over HTTPS.
- `udpecho.aob &` returns every UDP datagram sent to port 7.

To reach the server from the host in QEMU, forward a port by adding
`hostfwd=tcp:127.0.0.1:8080-:80` to `-netdev user,id=n0`, then open
`http://127.0.0.1:8080/`.

At most 64 TCP connections, 4 listening ports, 8 UDP sockets and 16 TLS
connections exist at once, shared with the kernel.

## Firewall

Without rules every connection may come in and go out; what comes in still needs a program that listens.
`firewall` shows the rules, and root changes them:

```
firewall add deny in                                   # nothing from outside
firewall add 1 allow in tcp port 80 from 10.0.2.0/24   # but the web server, for this network (before rule 1)
firewall add deny out udp to 192.0.2.7
firewall del 2
```

A rule is `allow|deny in|out [tcp|udp|ping] [port N[-M]] [from|to ADDRESS[/BITS]]`, for IPv4 and IPv6. The first
that fits decides. The port is this computer's for `in` and the other side's for `out`. Answers to what this computer
started always come in, so after `deny in` web pages still load.

The rules are the lines of `/etc/firewall.cfg`, read at the start and by `firewall reload`; lines with `#` are
comments, which `firewall add` and `del` do not keep. If the file is wrong, nothing comes in until it is right.

- A new rule is for new connections: those that are open go on.
- What is refused gets no answer. It looks as if there were no computer, not as if the port were closed.
- What finds and gives addresses (ARP, NDP, router advertisements, DHCP) always passes. `deny out` stops looking up
  names too, unless `allow out udp port 53` stands before it.
- The rules are for the whole computer, not for one program; what a program may do is in `AO_NEEDS`.

## Network settings

The network sets itself up: IPv4 from DHCP, IPv6 from the router. `netconf` shows the result, and root can decide otherwise:

```
netconf ip 192.168.1.5/24 192.168.1.1   # this address and gateway; without the gateway, only this network
netconf dns 1.1.1.1                     # for names, instead of the server that DHCP or the router gave
netconf ip6 off
netconf ip dhcp                         # by itself again; so do dns auto and ip6 auto
```

It works at once and stays after a restart. The settings are the lines of `/etc/network.cfg` without the word `netconf`,
read at the start and by `netconf reload`; lines with `#` are comments, which `netconf` does not keep when it changes
something. If the file is wrong it is not used: at the start the network then sets itself up.

- With a fixed address DHCP is not asked, so there is no DNS server from it: set one with `netconf dns`.
- Nothing checks whether another computer has the fixed address already.
- Open connections do not move to a new address: they end after a while.
- One network card, one IPv4 address and one gateway. A fixed IPv6 address and routes of your own cannot be set.

## Services

A service is a program that runs in the background from the start. Make `/etc/services.cfg`, with a name and a command on each
line, and restart:

```
# what runs from the start
web /user/httpd.aob
```

`service` shows what they do; `service stop web`, `service start web` and `service restart web` control one. A service that fails
starts again after a second, and stays off after five failures in a row, each within ten seconds. What it prints is in
`/tmp/web.log` until the next restart; it gets no keys. At most 16. A change to the file counts from the next restart.

## Folders

| Folder | What is in it |
|--------|---------------|
| `/user` | your files; a shell starts here, and `cd` alone comes back |
| `/bin` | programs. Type a name without `.aob` to run one from any folder; copy your own here too |
| `/etc` | settings (`aode.cfg`, `services.cfg`) and the version of the system files |
| `/dev` | devices: `null`, `zero`, `random` |
| `/proc` | what is running (`processes`), and the network (`net`) |
| `/tmp` | in memory: empty after every restart |
| `/usb` | a USB stick, while it is plugged in (`/usb2`, `/usb3`) |

AO OS makes them on the disk it uses at the first start, and renews the programs in `/bin` when they are another
version's. The folders and the programs that come with AO OS cannot be deleted, moved or written over; the files in
`/user` are never touched. A program is looked for in the current folder first, then in `/bin`.

## Available Commands

- `help` - Display available commands
- `clear` - Clear the screen
- `echo <text>` - Print text to the screen
- `about` - Display OS information with colors
- `kernel -v` or `kernel --version` - Display kernel version and build information
- `sysinfo` - Display system information (CPU, RAM, uptime)
- `diskinfo` - Display disk controller information
- `netstat` - Display PCI/network stack status
- `ping <host|address>` - Ask a computer to answer, over IPv4 or IPv6
- `udp-send <ip> <port> <text>` / `udp-listen` - Send UDP text and display the last received UDP packet
- `firewall` - Show or change what may come in and go out
- `netconf` / `dhcp` - Show or change the network settings, or ask DHCP again
- `nslookup <host>` - Look a name up
- `wget <url> [file]` - Fetch over HTTP or HTTPS
- `tcp-connect <ip> <port>`, `tcp-send <text>`, `tcp-recv`, `tcp-status`, `tcp-close` - Try a TCP connection by hand
- `sconsole --status` - Display serial console status
- `ls [folder]` - List files and folders
- `cat <filename>` - Display file contents
- `edit <filename>` - Edit file with simple text editor (ESC to save)
- `write <filename> <content>` - Create or modify a file
- `rm <filename>` - Remove a file
- `touch <filename>` - Create an empty file
- `cp <from> <to>` / `mv <from> <to>` / `rename <old> <new>` - Copy, move or rename a file
- `head <filename> [N]`, `wc <filename>`, `hexdump <filename>` - The first lines, the counts or the bytes of a file
- `tree` / `which <name>` / `checkfs` - Show all folders, find a command or file, name the filesystem
- `mkdir <dirname>` / `rmdir <dirname>` - Create or remove an empty directory
- `cd [dirname]` / `pwd` - Navigate and display the current directory
- `mount <type> <path>` / `umount <path>` / `mounts` - Manage and list VFS mounts
- `lsusb` - List USB devices; sticks are at `/usb`, `/usb2` and `/usb3`
- `volume [0-100]` - Show or set how loud it is; `play <file.wav>` plays sound files
- `lspci` - List the devices on PCI and which driver has them (`-`: none)
- `cat /proc/processes`, `cat /proc/cpus`, `cat /dev/null`, `cat /dev/random` - Use pseudo-filesystems and devices
- `aode` - Start the desktop; `aode exit` leaves it, `aode boot on` or `off` sets whether it starts at boot
- `keyb [en|bg]` - English or Bulgarian letters; Alt+Shift changes them too
- `install` - Reinstall AO OS, on the disk or stick it started from, using FAT12, FAT16, FAT32 or ext4
- `<name>` or `<name>.aob` - Run a program from here or from `/bin`; append `&` for background execution
- `mem` - Display memory usage statistics
- `uptime` / `date` - Display system uptime, or the date and time
- `ps`, `kill <pid>`, `waitpid <pid>`, `reap` - List, end, wait for and clear away processes
- `sleep <seconds>`, `calc 10 + 3`, `history`, `neofetch`
- `color <fg>` - Change text color (e.g., `color light_green`)
- `reboot` - Reboot the system
- `shutdown` - Switch the computer off

### Keys

| Key | At the prompt |
|-----|---------------|
| Left, Right, Home, End | move in the line |
| Backspace, Delete | take out the letter before or under the cursor |
| Up, Down | the last 10 commands |
| Tab | completes commands, programs, files and folders; shows what fits when there are several |
| PageUp, PageDown | earlier output |
| Ctrl+C | ends the running program; in the desktop it copies while text is selected |
| Ctrl+V | pastes, in the desktop |
| Alt+Shift | English or Bulgarian letters |
| The keys for the volume | louder, less loud, silent |

The Bulgarian keyboard is the traditional phonetic one: `q` is я, `w` в, `y` ъ, `v` ж, `x` ь, `` ` `` ч, `[` ш, `]` щ and
`\` ю. Commands are typed with English letters.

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
- **Round-robin scheduler** with 50ms time quantum, at 100Hz
- **Several processors** (up to 16): programs and the kernel run on all of them at the same time; each has a queue of its own, and one without work takes from the others
- **Background jobs**: `.aob` programs can run detached with `&`, allowing multiple isolated user processes to share CPU time
- **Threads**: a program may have up to eight besides its first one; they share its memory and handles and run on several processors at the same time
- **Handles**: files, pipes and the terminal; a child gets its input, output and errors from its parent (`ao_spawn_with`)
- **waitpid/sleep**: user programs can wait for child process exit and sleep on scheduler wakeup ticks
- **Context switching** saves/restores all 15 GPRs + CPU interrupt frame (RIP, CS, RFLAGS, RSP, SS)
- **TSS** provides RSP0 for automatic ring 3 -> ring 0 stack switching on interrupts
- **Syscall interface** via `int 0x80` allows user programs to request kernel services, TCP, UDP and TLS sockets included

## Limitations

- The screen, the keyboard, the mouse, sound, windows, USB and the shell's own commands still share one lock (`kernel/smp/lock.c`), and
  so do the network's packets and what is read from a disk, each with their own. All devices interrupt the first processor
- Programs start children (`ao_spawn`) and wait for them; there are no
  process groups, and Ctrl+C does not reach a shell pipeline. There is no `fork`, by design
- 256 processes and threads together. Signal handlers run in a program's first thread only
- The C library is small: no floating point (programs have no SSE), no `FILE*`
- Only Latin and Cyrillic letters can be drawn; other characters are kept, but not seen. `cat`, `edit` and notepad also open old files in
  Windows-1251, and `edit` and notepad save them as they were
- File names have up to 255 bytes, on ramfs 63. Damaged UTF-8 is not a name. On FAT a name that fits 8.3 with both small and capital letters is stored in capitals. No permissions
- `mount` and `umount` do not last over a restart
- Browser: 1 MB of a page at most; pages that are made by scripts stay empty. Forms and logging in work where a site does not need scripts for it; closing the browser logs out, and two browser windows do not share it. No files can be sent, a text area is one line, and going back empties what was typed.
- IOMMU: Intel's only, not AMD's; without one, or if it was switched off in the firmware, devices reach all memory. The graphics processor's own IOMMU stays off.
- UEFI: 64-bit firmware without Secure Boot, a screen with 32-bit color, and no boot menu (`install` in the shell does the same).
- `install` makes a GPT on an eMMC, NVMe or SATA drive. The disk or stick AO OS was started from stays as it is, without a table if it had none.
- NVMe: the first drive that works, with sectors of 512 bytes, up to 2 TB. A drive that does not answer for 10 seconds is off until the next start.
- SATA: up to 4 disks that are there from the start, with sectors of 512 bytes, up to 2 TB; no CD drives. One that does not answer for 30 seconds is off.
- NVMe, SATA and IDE disks interrupt when they are done, and who waits for them sleeps. eMMC and USB disks are still asked: while other programs are busy, a slow one moves at most 6 MB a second.
  One command runs at a time, and only one program at a time reads from a disk; what was read lately comes from memory for all at once, until a file is changed
- USB: only xHCI controllers (computers since about 2012). Sticks need FAT12/16/32, not exFAT or NTFS, and
  512-byte sectors; only the first FAT or ext4 partition is used, in an MBR or a GPT. ext4 survives that; ext2 and ext3 are read only. Pulling a stick out during a write can damage its files.
  It is slower than the hardware allows, and a hub works at USB 2 speed
- Sound: only HD Audio (most computers since 2004), without HDMI and without recording. Chips that need more than the standard says stay silent. The volume is 70% after each start; no MP3
- When the computer's own disk has AO OS too, one started from a stick uses, and installs to, the computer's disk
- One network card; UDP datagrams are limited to one Ethernet frame (1472 bytes, 1232 to an IPv6 address; no IP fragments)
- IPv6 addresses come from what routers announce (SLAAC): there is no DHCPv6, and only one router is used at a time. They are random and new at each start. TCP over IPv6 sends at most 1220 bytes in a packet, which every path carries, instead of finding out how much fits
- Programs are flat images without dynamic linking or shared libraries; there is no ELF support, by design. What a program may do is what it says itself (`AO_NEEDS`): that protects from its mistakes, not from its author
- Inter-process communication: pipes, without names, and shared memory (`ao_shared`), up to 16 pieces of 4 MB, which any program with `AO_START` can open. In the shell one `|` per line, from a program or a printing command (`cat`, `ls`, ...) into a program
- Memory: all of it is used, up to 16 TB; devices get theirs below 4 GB. There is no swapping, and memory that programs were promised can run out when they touch it. A mapped file is a copy: changes are not saved
- Signals: SIGINT (Ctrl+C), SIGKILL, SIGTERM, SIGUSR1/2 and SIGCHLD. Handlers run
  one at a time; `ao_sleep_ticks`, `ao_waitpid`, `ao_accept`, `ao_poll` and the
  calls that receive from a socket return early for them, other blocking calls finish first

## Roadmap

- [ ] Better packet timeout tuning and interrupt diagnostics
- [ ] exFAT on USB sticks
- [ ] FAT write optimizations
- [ ] Certificate revocation checks

## Documentation

For detailed documentation, see the `documentation/` folder:
- **BUILD.md** - Detailed build instructions and toolchain setup
- **FEATURES.md** - Comprehensive feature list and roadmap
- **AOB.md** - The program format, and what a program may do
- **AODE.md** - The desktop: how it works, its decisions and limits
- **AODE_APPS.md** - The desktop's programs, and how to write one
- **CHANGELOG.md** - Version history and changes
- **CONTRIBUTING.md** - Guidelines for contributing

## License

Copyright (C) 2026 Aleksandar Ovcharov and contributors

AO OS is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License,
version 3, as published by the Free Software Foundation. It comes without any warranty. The full text is in
[LICENSE](LICENSE).

It was under the MIT License until December 2026. Code from that time keeps its notice, which is in
[documentation/LICENSE-MIT.txt](documentation/LICENSE-MIT.txt).

## Author

Aleksandar Ovcharov
