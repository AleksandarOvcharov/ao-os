# Contributing to AO OS

Thank you for your interest in contributing to AO OS!

How the kernel is built up is in [ARCHITECTURE.md](ARCHITECTURE.md).

## Development Setup

1. Fork the repository
2. Clone your fork
3. Install the required tools ([BUILD.md](BUILD.md))
4. Create a feature branch: `git checkout -b feature-name`
5. Make your changes
6. Build and test your changes (see [Testing](#testing))
7. Commit your changes: `git commit -am 'Add feature'`
8. Push to your fork: `git push origin feature-name`
9. Create a Pull Request

## Code Style

### C Code

- Use 4 spaces for indentation (no tabs)
- Opening braces on the same line for functions
- Use descriptive variable names
- Add comments for complex logic
- Keep functions focused and small

### Assembly Code

- Use meaningful labels
- Comment non-obvious instructions
- Follow the existing style in boot.asm

## Adding New Features

### Adding a New Command

1. Add the command handler in a file under `kernel/shell/commands/` and declare it in `include/commands.h`
2. Add it to the command table in `kernel/shell/core/dispatch.c`
3. Add it to `help` (`kernel/shell/commands/help.c`) and to [COMMANDS.md](COMMANDS.md)
4. Test thoroughly

### Adding a New Driver

1. Create header file in `include/`
2. Create implementation in a folder of `kernel/drivers/`; the Makefile finds new `.c` files by itself
3. Include and initialize it in `kernel/core/kernel.c`. A PCI driver gets its devices from `pci_start()` (`include/pci.h`)
4. Read about [locks](ARCHITECTURE.md#locks) if it is used by several processors

### Changing Storage or Filesystems

1. Keep the generic interface in `include/fs.h` independent of FAT internals
2. Update the shared FAT implementation in `kernel/fs/fat/`
3. Preserve both FAT copies and FAT32 FSInfo metadata on allocation/free paths
4. Add a regression case to `tools/tests/fat_host_test.c`
5. Run `make test-fat` before boot testing

## Testing

Always test your changes with:

```bash
make -j8 test-quick   # while you work: about a minute
make test-qemu-smp    # then the group of what you changed; most take one part, as in: python tools/tests/qemu_smp.py 4
make test-qemu test-qemu-aode test-qemu-usb test-qemu-uefi test-qemu-iommu test-qemu-smp test-qemu-memory test-qemu-big test-qemu-process test-qemu-disk test-qemu-net test-qemu-hardware   # all, before a merge
make run
```

| Test | What it covers |
|------|----------------|
| `test-quick` | all tests for this computer (`test-host`), and one start in QEMU with 4 processors where files, pipes, memory, programs, signals, TCP and TLS are used at once |
| `test-kernel` | paths, strings, page ranges, the keyboard, UTF-8, the editor's text and the headers of programs |
| `test-browser` | the browser's addresses and pages, also damaged ones |
| `test-aode` | the desktop's windows, menu, taskbar and settings file |
| `test-fat`, `test-ramfs` | the filesystems |
| `test-shell` | the shell's file commands |
| `test-net`, `test-tls` | network messages, TCP, cryptography and TLS |
| `test-qemu` | file, memory and process calls of a program, UTF-8 files, a slow disk |
| `test-qemu-aode` | the desktop, its programs, the command line, several terminals, Cyrillic and the installer, by mouse and keyboard |
| `test-qemu-smp` | 1, 2, 4 and 8 processors: speed, many processes at once, killing one that runs elsewhere; files, pipes, memory, signals, TCP and TLS all at once |
| `test-qemu-big` | 1 to 8 GB of memory, all of it used, and devices that reach only the first 4 GB; needs 6 GB free |
| `test-qemu-disk` | large files on each kind of disk, how fast, whether others can work meanwhile, and disks that interrupt |
| `test-qemu-memory` | program files, also damaged ones, and what a program may do; memory at the first touch, mappings, what ends a program, running out, and the kernel's own protection |
| `test-qemu-net` | IPv6 through a router, and between two computers without one; many connections at once; resumed TLS sessions; the firewall; the settings |
| `test-qemu-hardware` | switching off and restarting on two chipsets, which driver has which device, and what is heard when programs play |
| `test-qemu-process` | threads, locks, pipes, what children have as input and output, the C library, shared memory, services, how programs with threads end; with 1 and 4 processors |
| `test-qemu-usb` | USB keyboard, mouse, sticks and hubs, pulling them out, and starting from a stick |

On Linux, `make -j8 test-host HOST_CC="gcc -fsanitize=address,undefined"` also finds wrong memory accesses.

GitHub runs all of them for every push to `main` and `aode-*` that changes more than documents, each QEMU group on a computer of its own, the first seven with the compiler's memory checkers.

`make test-fat` needs only a host C compiler (it builds `tools/mkfs/` and `tools/fsck-ao.c`). It exercises FAT12, FAT16,
and FAT32 images, multi-cluster I/O, cluster reuse, expanding directories, and
corrupted FAT chains. A storage-related pull request should include this test;
other changes should run it whenever they touch ATA, filesystem, installer, or
boot-sector code.

Test in QEMU and at least one other virtualization platform if possible.

## Pull Request Guidelines

- Provide a clear description of the changes
- Reference any related issues
- Ensure the code compiles without warnings
- Test all affected functionality
- Describe what users see in the matching document and in CHANGELOG.md; keep the README short
- Keep commits atomic and well-described

## License

AO OS is under the GNU General Public License, version 3 (see `LICENSE`). By sending a contribution you agree that it is
published under that license.

## Questions?

Feel free to open an issue for discussion before starting major work.
