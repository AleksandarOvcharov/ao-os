# AO OS

A 64-bit operating system for PCs, written from scratch in C and assembly: its own boot loader, kernel, file systems, network
with HTTPS, and an optional desktop.

![The desktop of AO OS](documentation/images/desktop.png)

It starts in a terminal, like MS-DOS did:

![The terminal of AO OS](documentation/images/terminal.png)

## Highlights

- **Starts by itself** with BIOS or UEFI, without GRUB
- **Runs many programs** on up to 16 processors, each protected from the others
- **Keeps files** on FAT12, FAT16, FAT32 and ext4, on IDE, SATA, NVMe, eMMC and USB disks
- **Goes online** with IPv4, IPv6 and its own TLS 1.3, and has a firewall and a text browser
- **Has a desktop** with windows, a start menu and 15 programs, if you want one
- **Runs your programs**, written in C with a small library

## Try it

You need `nasm`, QEMU, Make and a C compiler. On Linux or WSL:

```bash
sudo apt install build-essential nasm qemu-system-x86
git clone https://github.com/AleksandarOvcharov/ao-os.git
cd ao-os
make CC=gcc LD=gcc OBJCOPY=objcopy run
```

For macOS and Windows see [Building](documentation/BUILD.md).

Press Enter in the boot menu, then try:

| Type | To |
|------|----|
| `help` | see all commands |
| `aode` | start the desktop |
| `snake` | play |
| `wget https://example.com` | fetch a web page |
| `install` | keep your files after a restart |

## Documentation

| | |
|-|-|
| [User guide](documentation/USER_GUIDE.md) | how to use it |
| [Commands](documentation/COMMANDS.md) | everything the shell knows |
| [Installing](documentation/INSTALL.md) | on a USB stick or a laptop |
| [Writing programs](documentation/PROGRAMMING.md) | your first program, step by step |
| [Architecture](documentation/ARCHITECTURE.md) | how it works inside |
| [All documents](documentation/README.md) | network, desktop, file formats, contributing and more |

## Good to know

AO OS is a hobby project. It is tested in QEMU and not yet on real hardware, and nobody has audited its security, so do not
trust it with important data. What it cannot do is listed in [Features and limits](documentation/FEATURES.md#limits).

## License

Copyright (C) 2026 Aleksandar Ovcharov and contributors. Free software under the [GNU GPL, version 3](LICENSE), without any
warranty. Code from before December 2026 was under the [MIT License](documentation/LICENSE-MIT.txt).
