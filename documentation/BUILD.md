# Building AO OS

- [What you need](#what-you-need)
- [Linux and WSL](#linux-and-wsl)
- [macOS](#macos)
- [Windows](#windows)
- [Build and run](#build-and-run)
- [Other virtual machines](#other-virtual-machines)
- [Problems](#problems)

## What you need

| Tool | For |
|------|-----|
| `nasm` | the assembly code |
| `x86_64-elf-gcc` and its binutils | the kernel and the programs |
| `gcc` | the small tools that run on your computer |
| GNU Make, and a shell with `awk` | the build |
| QEMU (`qemu-system-x86_64`) | running AO OS |

Some tests also need Python 3, `openssl` and `e2fsprogs`, see [CONTRIBUTING.md](CONTRIBUTING.md#testing).

## Linux and WSL

```bash
sudo apt install build-essential nasm qemu-system-x86
make CC=gcc LD=gcc OBJCOPY=objcopy run
```

On x86-64 Linux the normal `gcc` can build AO OS, and this is what the tests on GitHub use. Give the three settings to every
`make` command, or put this in your shell once:

```bash
alias aomake='make CC=gcc LD=gcc OBJCOPY=objcopy'
```

<details>
<summary>With a cross-compiler instead</summary>

Then plain `make` works.

```bash
sudo apt install libgmp3-dev libmpfr-dev libisl-dev libmpc-dev texinfo

wget https://ftp.gnu.org/gnu/binutils/binutils-2.42.tar.gz
tar -xzf binutils-2.42.tar.gz
mkdir binutils-2.42/build && cd binutils-2.42/build
../configure --target=x86_64-elf --prefix=/usr/local --disable-nls --disable-werror
make -j$(nproc) && sudo make install
cd ../..

wget https://ftp.gnu.org/gnu/gcc/gcc-14.1.0/gcc-14.1.0.tar.gz
tar -xzf gcc-14.1.0.tar.gz
mkdir gcc-14.1.0/build && cd gcc-14.1.0/build
../configure --target=x86_64-elf --prefix=/usr/local --disable-nls --enable-languages=c --without-headers
make -j$(nproc) all-gcc all-target-libgcc
sudo make install-gcc install-target-libgcc
```

</details>

## macOS

```bash
brew install nasm x86_64-elf-gcc x86_64-elf-binutils qemu
make run
```

## Windows

The simplest way is WSL: install Ubuntu and follow [Linux and WSL](#linux-and-wsl).

Without WSL you need these programs in your `PATH`:

- `x86_64-elf-gcc`, built for Windows
- NASM and QEMU for Windows
- MinGW-w64 with `gcc` and `mingw32-make`
- Git for Windows, for `sh`, `awk`, `cp` and the like: add `C:\Program Files\Git\usr\bin`

Then use `mingw32-make` wherever these documents say `make`.

`.\run.ps1` in PowerShell does the same as `make run`, and finds Git's tools, MinGW in `C:\MinGW` and QEMU by itself.
`.\run.ps1 run-disk` adds a second, empty disk.

## Build and run

| Command | What it does |
|---------|--------------|
| `make` | builds `ao-os.iso`, a disk image of 64 MB (not a CD image, despite its name) |
| `make run` | builds and starts it in QEMU; the kernel's log appears in your terminal |
| `make run-disk` | the same, with a second, empty disk |
| `make usb` | builds `ao-os-usb.img` for a USB stick; it starts with BIOS and UEFI |
| `make host-tools` | the tools and the C library for building programs |
| `make -C examples` | the example programs |
| `make test-quick` | the tests to run while working, about a minute with `-j8` |
| `make clean` | deletes everything that was built |

`-j8` builds with eight jobs at once.

What `make` does:

1. It builds the programs in `apps/` into `.aob` files and puts them into the kernel.
2. It compiles the kernel and links `build/ao-os.elf`.
3. It assembles the two stages of the boot loader.
4. It puts all of them into the image ([layout](ARCHITECTURE.md#the-disk)).

New `.c` files are found by themselves.

## Other virtual machines

AO OS is only tested in QEMU. For VirtualBox or VMware, create a 64-bit machine of the type "Other" with 64 MB of memory and
an IDE or SATA disk, and convert the image first:

```bash
qemu-img convert -O vdi ao-os.iso ao-os.vdi      # VirtualBox
qemu-img convert -O vmdk ao-os.iso ao-os.vmdk    # VMware
```

There is probably no network there, because their usual network cards have no driver in AO OS.

## Problems

| What you see | What to do |
|--------------|------------|
| `x86_64-elf-gcc: command not found` or `Permission denied` | on Linux and WSL use `make CC=gcc LD=gcc OBJCOPY=objcopy`; otherwise install the cross-compiler |
| `nasm: No such file or directory` | install NASM, or add its folder to `PATH` |
| `make: command not found` on Windows | use `mingw32-make` |
| `awk: command not found` on Windows | add `C:\Program Files\Git\usr\bin` to `PATH` |
| odd errors after changing the compiler | `make clean`, then build again |
| no keys arrive | click into the QEMU window |
| my files are gone | type `install` in AO OS first; without it files are only in memory |
| a blue screen | the serial output in your terminal has the same registers; see [ARCHITECTURE.md](ARCHITECTURE.md#when-something-goes-wrong) |
