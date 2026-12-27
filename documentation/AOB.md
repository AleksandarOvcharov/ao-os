# AOB: the program format of AO OS

AO OS runs one kind of file: `.aob`. A program is written in C against `include/ao.h`, linked by the
compiler, and turned into an `.aob` by `tools/aobcompile` on the computer that builds it. The structure is
in `include/aob.h`; the kernel's check is `kernel/aob/format.c`, its loader `kernel/aob/aob.c`. How to write programs is
in [PROGRAMMING.md](PROGRAMMING.md).

## The file

All numbers are little-endian.

| Part | Size | |
|------|------|-|
| header | 72 bytes | below |
| code | `code_size` | the image as it lies in memory: code, constants, variables with a value |
| addresses | `reloc_count` × 4 | version 3: where in the image an address stands |

| At | Bytes | Field | |
|----|-------|-------|-|
| 0 | 4 | `magic` | `41 4F 42 00`, "AOB" and a zero |
| 4 | 2 | `version` | 1, 2 or 3 |
| 6 | 2 | `flags` | 1: the program opens a window; the others are 0 |
| 8 | 4 | `entry_point` | where it starts, from the start of the image; inside the code |
| 12 | 4 | `code_size` | bytes that come from the file, at least 1 |
| 16 | 4 | `text_size` | how much of the image is read-only and can be run; a multiple of 4096 |
| 20 | 4 | `bss_size` | bytes of zeros after the code |
| 24 | 32 | `name` | shown by `ps`; ends with a zero if it is shorter; no control characters |
| 56 | 4 | `reloc_count` | at most `code_size` / 8 |
| 60 | 4 | `needs` | the program's rights, below |
| 64 | 8 | | 0 |

The kernel refuses a file that breaks any of this, that is shorter than it says, or that says something this
version does not know.

## In memory

- **Version 3** runs at any address. The kernel picks one at random at each start and adds it to every
  8-byte word that the last part of the file names. The offsets are multiples of 8, each larger than the one
  before, and inside the code. The image has at most 64 MiB.
- **Version 2** is linked for the address 0x200000 and has at most 6 MiB. `reloc_count` and `needs` have no
  meaning.
- **Version 1** is like 2, without `text_size`: all of the image can be written and run.

The first `text_size` bytes are read-only; the rest can be written but not run. The zeros, the stack and the
heap get memory when the program touches them. The arguments are at 0x91000 (`ao_argc`, `ao_argv`).

## What a program may do

A program says once, in one of its files, what it needs:

```c
AO_NEEDS(AO_READ | AO_NET);     /* or AO_NEEDS(0); */
```

| Right | Value | Without it these fail |
|-------|-------|-----------------------|
| `AO_READ` | 1 | opening files, looking into folders, changing the folder, `ao_mmap` of a file |
| `AO_WRITE` | 2 | making, changing and deleting files and folders |
| `AO_START` | 4 | starting programs, and memory shared with others |
| `AO_NET` | 8 | the network |
| `AO_DISK` | 16 | installing AO OS on a disk (`include/ao/install.h`), which only root may |

The screen, the keyboard, the mouse, the clipboard, the clock and memory are for everyone. A program that is
started by another one has no right that the other does not have: `files.aob` asks for the network only
because it can start the browser.

This protects from a mistake in the program, not from its author: a page that takes over the browser cannot
read files. A program without the line, and one of version 1 or 2, may do everything.

## Building one

    make host-tools
    x86_64-elf-gcc -std=gnu99 -ffreestanding -nostdlib -O2 -mno-red-zone -mno-sse -Iinclude -fpie -pie \
        -fvisibility=hidden -Wl,--no-dynamic-linker -e _start -Wl,-z,max-page-size=4096 prog.c -o prog.out
    build/aobcompile prog.out prog.aob

`-w` in front sets the flag for a window. A pointer in a packed structure, at an address that is not a
multiple of 8, is refused. With `-fno-pie -no-pie -Wl,-Ttext-segment=0x200000` the same tool makes a
version 2 file.

There are no shared libraries, and AO OS does not run ELF files.
