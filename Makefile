# AO OS Makefile

AS = nasm
CC = x86_64-elf-gcc
LD = x86_64-elf-gcc
OBJCOPY = x86_64-elf-objcopy

ASFLAGS_ELF = -f elf64
ASFLAGS_BIN = -f bin
CFLAGS  = -std=gnu99 -ffreestanding -O2 -Wall -Wextra -Wvla -Wframe-larger-than=2560 -Iinclude \
          -I$(KERNEL_DIR)/drivers/include \
          -mno-red-zone -mcmodel=kernel -mno-sse -mno-mmx -mno-sse2 \
          -fno-pie -MMD -MP
LDFLAGS = -T linker.ld -ffreestanding -O2 -nostdlib -no-pie -lgcc

BUILD_DIR      = build
BOOT_DIR       = boot
BOOTLOADER_DIR = bootloader
KERNEL_DIR     = kernel
DRIVERS_DIR    = $(KERNEL_DIR)/drivers

# Output — raw bootable disk image named .iso for familiarity
ISO_FILE = ao-os.iso
# Room for the kernel in the boot area (include/bootlayout.h)
KERNEL_MAX_SECS := $(shell awk '/define BOOT_KERNEL_MAX_SECTORS/ {print $$3}' include/bootlayout.h)
KERNEL_LBA      := $(shell awk '/define BOOT_KERNEL_LBA/ {print $$3}' include/bootlayout.h)
STAGE2_SECS     := $(shell awk '/define BOOT_STAGE2_SECTORS/ {print $$3}' include/bootlayout.h)

BOOT_OBJ = $(BUILD_DIR)/boot.o $(BUILD_DIR)/interrupt.o $(BUILD_DIR)/gdt_asm.o $(BUILD_DIR)/smp_asm.o

# Every .c file under kernel/ is part of the kernel; its object mirrors the
# path under build/.
C_SRCS = $(wildcard $(KERNEL_DIR)/*/*.c $(KERNEL_DIR)/*/*/*.c $(KERNEL_DIR)/*/*/*/*.c)
KERNEL_OBJS = $(C_SRCS:%.c=$(BUILD_DIR)/%.o) $(BUILD_DIR)/apps_data.o

# The programs every installation gets, built into .aob files and carried inside the kernel. Those in
# apps/window/ open a window on the desktop, those in apps/terminal/ run in its terminal, and apps/desktop/ is the
# desktop itself. A program is
# NAME.c, or a folder NAME/ with a main.c; all .c files there and one folder below belong to it.
# Small rather than fast: they are all in the kernel, which has to end below 2 MB (linker.ld).
# noseparate-code: the linker of Linux would fill each part up to a whole page, 190 KB in all on a disk.
APP_CFLAGS = -std=gnu99 -Wall -Wextra -ffreestanding -Os -nostdlib -mno-red-zone -mno-sse -fpie -pie -fvisibility=hidden \
             -Ilib/include -Iinclude -Iapps -e _start -Wl,--no-dynamic-linker -Wl,-z,max-page-size=4096,-z,noseparate-code
# The C library of programs. Only what a program uses gets into it; main() instead of _start() is one such use.
LIBAO = $(BUILD_DIR)/libao.a
LIBAO_OBJS = $(patsubst %.c,$(BUILD_DIR)/%.o,$(wildcard lib/*/*.c))
AR = $(OBJCOPY:objcopy=ar)
APP_NAMES = $(basename $(notdir $(wildcard apps/*/*.c))) $(notdir $(patsubst %/main.c,%,$(wildcard apps/*/*/main.c)))
APP_AOBS = $(patsubst %,$(BUILD_DIR)/apps/%.aob,$(sort $(APP_NAMES)))
app_srcs = $(wildcard apps/*/$1.c apps/*/$1/*.c apps/*/$1/*/*.c) $(SRCS_$1)
# The browser has the kernel's HTTP parsers
SRCS_browser = $(addprefix $(KERNEL_DIR)/net/http/,url.c headers.c body.c) $(KERNEL_DIR)/lib/string.c
FLAGS_browser = -I$(KERNEL_DIR)/net/http -Iinclude
# The weather gets its answers as the browser gets pages
SRCS_weather = $(wildcard apps/window/browser/net/*.c) $(SRCS_browser)
FLAGS_weather = $(FLAGS_browser) -Iapps/window/browser

# The desktop draws with the same functions as programs' windows in the kernel
SRCS_aode = $(addprefix $(KERNEL_DIR)/window/,canvas.c textfont.c)
FLAGS_aode = -I$(KERNEL_DIR)/window -O2

KERNEL_ELF  = $(BUILD_DIR)/ao-os.elf
KERNEL_BIN  = $(BUILD_DIR)/ao-os.bin
STAGE1_BIN  = $(BUILD_DIR)/stage1.bin
STAGE2_BIN  = $(BUILD_DIR)/stage2.bin
DISK_IMG    = $(BUILD_DIR)/ao-os.img

# Host compiler for the tools in tools/ (override: make HOST_CC=cc)
HOST_CC ?= gcc

.PHONY: all clean run run-disk iso usb test-host test-quick test-ext4 test-fat test-net test-kernel test-aode test-ramfs test-browser test-apps test-shell test-tls test-qemu test-qemu-aode test-qemu-usb test-qemu-uefi test-qemu-iommu test-qemu-smp test-qemu-memory test-qemu-big test-qemu-process test-qemu-disk test-qemu-net test-qemu-hardware host-tools

all: iso

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# ── Bootloader ─────────────────────────────────────────────────────────────

$(STAGE1_BIN): $(BOOTLOADER_DIR)/stage1.asm include/bootlayout.h | $(BUILD_DIR)
	$(AS) $(ASFLAGS_BIN) -I$(BOOTLOADER_DIR)/ -DSTAGE2_SECS=$(STAGE2_SECS) $< -o $@

$(STAGE2_BIN): $(BOOTLOADER_DIR)/stage2.asm $(wildcard $(BOOTLOADER_DIR)/stage2/*.asm $(BOOTLOADER_DIR)/stage2/*/*.asm) $(KERNEL_BIN) include/bootlayout.h | $(BUILD_DIR)
	@secs=$$(( ($$(wc -c < $(KERNEL_BIN)) + 511) / 512 )); \
	 if [ $$secs -gt $(KERNEL_MAX_SECS) ]; then \
	     echo "error: the kernel is $$secs sectors, the boot area holds $(KERNEL_MAX_SECS)"; exit 1; fi; \
	 echo "nasm stage2 (KERNEL_SECS=$$secs)"; \
	 $(AS) $(ASFLAGS_BIN) -I$(BOOTLOADER_DIR)/ -DKERNEL_SECS=$$secs -DKERNEL_LBA=$(KERNEL_LBA) -DSTAGE2_SECS=$(STAGE2_SECS) $< -o $@

# ── Kernel ELF objects ─────────────────────────────────────────────────────

$(BUILD_DIR)/boot.o: $(BOOT_DIR)/boot.asm | $(BUILD_DIR)
	$(AS) $(ASFLAGS_ELF) -I$(BOOT_DIR)/ $< -o $@

$(BUILD_DIR)/interrupt.o: $(BOOT_DIR)/interrupt.asm $(wildcard $(BOOT_DIR)/interrupt/*.asm) | $(BUILD_DIR)
	$(AS) $(ASFLAGS_ELF) -I$(BOOT_DIR)/ $< -o $@

$(BUILD_DIR)/%_asm.o: $(BOOT_DIR)/%.asm | $(BUILD_DIR)
	$(AS) $(ASFLAGS_ELF) -I$(BOOT_DIR)/ $< -o $@

# ── Kernel C objects ───────────────────────────────────────────────────────

$(BUILD_DIR)/%.o: %.c | $(BUILD_DIR)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

$(KERNEL_ELF): $(BOOT_OBJ) $(KERNEL_OBJS)
	$(LD) $(LDFLAGS) -o $@ $^

$(KERNEL_BIN): $(KERNEL_ELF)
	$(OBJCOPY) -O binary $< $@

# ── Assemble disk image ────────────────────────────────────────────────────
# Layout:
#   sector 0        : stage1 (MBR)
#   sectors 1-6     : stage2
#   sectors 7+      : kernel flat binary

$(DISK_IMG): $(STAGE1_BIN) $(STAGE2_BIN) $(KERNEL_BIN) | $(BUILD_DIR)
	@KSECS=$$(( ($$(wc -c < $(KERNEL_BIN)) + 511) / 512 )); \
	 echo "Kernel: $$KSECS sectors ($$(wc -c < $(KERNEL_BIN)) bytes)"
	dd if=/dev/zero of=$@ bs=512 count=131072 2>/dev/null
	dd if=$(STAGE1_BIN) of=$@ bs=512 seek=0 conv=notrunc 2>/dev/null
	dd if=$(STAGE2_BIN) of=$@ bs=512 seek=1 conv=notrunc 2>/dev/null
	dd if=$(KERNEL_BIN) of=$@ bs=512 seek=$(KERNEL_LBA) conv=notrunc 2>/dev/null

# ── Copy disk image to .iso (raw bootable image, .iso extension) ────────────
$(ISO_FILE): $(DISK_IMG)
	cp $< $@
	@echo "ISO built: $@"

iso: $(ISO_FILE)

# ── The same, with a FAT volume that holds the UEFI loader: starts on a BIOS and on UEFI ────────

$(BUILD_DIR)/uefi_header.o: $(BOOTLOADER_DIR)/uefi/header.asm | $(BUILD_DIR)
	$(AS) $(ASFLAGS_ELF) $< -o $@

$(BUILD_DIR)/bootx64.efi: $(BOOTLOADER_DIR)/uefi/loader.c $(BOOTLOADER_DIR)/uefi/font.h $(BOOTLOADER_DIR)/uefi/uefi.ld $(BUILD_DIR)/uefi_header.o include/bootinfo.h include/bootlayout.h
	$(CC) -std=gnu99 -ffreestanding -O2 -Wall -Wextra -Iinclude -mno-red-zone -mno-sse -fpie -fvisibility=hidden -c $< -o $(BUILD_DIR)/uefi_loader.o
	$(LD) -T $(BOOTLOADER_DIR)/uefi/uefi.ld -nostdlib -static -no-pie -Wl,-z,max-page-size=4096 -Wl,--build-id=none -Wl,--no-warn-rwx-segments -o $(BUILD_DIR)/bootx64.elf $(BUILD_DIR)/uefi_header.o $(BUILD_DIR)/uefi_loader.o
	$(OBJCOPY) -O binary $(BUILD_DIR)/bootx64.elf $@

$(BUILD_DIR)/mkusb: tools/mkusb.c tools/hostio.h $(wildcard $(KERNEL_DIR)/fs/fat/*.c) | $(BUILD_DIR)
	$(HOST_CC) -std=gnu99 -Wall -Wextra $(if $(findstring mingw,$(shell $(HOST_CC) -dumpmachine)),-mno-ms-bitfields) -Iinclude -Itools \
	    $< $(KERNEL_DIR)/fs/fat/*.c $(DRIVERS_DIR)/storage/block_cache.c $(DRIVERS_DIR)/storage/gpt.c $(KERNEL_DIR)/lib/string.c -o $@

ao-os-usb.img: $(DISK_IMG) $(STAGE1_BIN) $(BUILD_DIR)/bootx64.efi $(BUILD_DIR)/mkfs-ao $(BUILD_DIR)/mkusb
	cp $(DISK_IMG) $@
	$(BUILD_DIR)/mkfs-ao -F 16 -n "AO OS" -R 2048 --keep-reserved -q $@
	$(BUILD_DIR)/mkusb $@ $(STAGE1_BIN) $(BUILD_DIR)/bootx64.efi

usb: ao-os-usb.img

# ── Run targets ────────────────────────────────────────────────────────────

run: iso
	qemu-system-x86_64 -drive file=$(ISO_FILE),format=raw,index=0,media=disk \
	                    -netdev user,id=n0 -device ne2k_pci,netdev=n0,mac=52:54:00:12:34:56 \
	                    -device intel-hda -device hda-output \
	                    -serial stdio -m 32 -rtc base=localtime

# AO OS's own FAT formatter / checker (no dosfstools needed)
$(BUILD_DIR)/mkfs-ao: $(wildcard tools/mkfs/*) tools/hostio.h | $(BUILD_DIR)
	$(HOST_CC) -std=gnu99 -Wall -Wextra -O2 $(filter %.c,$^) -o $@

$(BUILD_DIR)/fsck-ao: tools/fsck-ao.c tools/hostio.h | $(BUILD_DIR)
	$(HOST_CC) -std=gnu99 -Wall -Wextra -O2 $< -o $@

$(BUILD_DIR)/aobcompile: tools/aobcompile.c include/aob.h | $(BUILD_DIR)
	$(HOST_CC) -std=gnu99 -Wall -Wextra -O2 $< -o $@

$(BUILD_DIR)/mkapps: tools/mkapps.c | $(BUILD_DIR)
	$(HOST_CC) -std=gnu99 -Wall -Wextra -O2 $< -o $@

$(BUILD_DIR)/lib/%.o: lib/%.c | $(BUILD_DIR)
	@mkdir -p $(@D)
	$(CC) -std=gnu99 -Wall -Wextra -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -O2 -mno-red-zone -mno-sse \
	    -fpie -fvisibility=hidden -Ilib/include -Iinclude -MMD -MP -c $< -o $@

$(LIBAO): $(LIBAO_OBJS)
	rm -f $@
	$(AR) rcs $@ $^

.SECONDEXPANSION:
$(BUILD_DIR)/apps/%.aob: $$(call app_srcs,$$*) $$(wildcard apps/*/*.h apps/*/$$*/*.h apps/*/$$*/*/*.h) $(wildcard include/ao*.h include/ao*/*.h) $(KERNEL_DIR)/net/http/http_parse.h $(KERNEL_DIR)/window/canvas.h $(LIBAO) $(BUILD_DIR)/aobcompile
	@mkdir -p $(@D)
	$(CC) $(APP_CFLAGS) $(FLAGS_$*) -o $(BUILD_DIR)/apps/$*.out $(call app_srcs,$*) $(LIBAO)
	$(BUILD_DIR)/aobcompile $(if $(wildcard apps/window/$*.c apps/window/$*/main.c),-w) $(BUILD_DIR)/apps/$*.out $@ $* > /dev/null

$(BUILD_DIR)/apps_data.c: $(APP_AOBS) $(BUILD_DIR)/mkapps
	$(BUILD_DIR)/mkapps $@ $(APP_AOBS)

$(BUILD_DIR)/apps_data.o: $(BUILD_DIR)/apps_data.c
	$(CC) $(CFLAGS) -c $< -o $@

host-tools: $(LIBAO) $(BUILD_DIR)/mkfs-ao $(BUILD_DIR)/fsck-ao $(BUILD_DIR)/aobcompile

floppy.img: $(BUILD_DIR)/mkfs-ao
	@echo "Creating floppy.img..."
	dd if=/dev/zero of=floppy.img bs=512 count=2880 2>/dev/null
	$(BUILD_DIR)/mkfs-ao -F 12 -n AOFLOPPY -q floppy.img

run-disk: iso floppy.img
	qemu-system-x86_64 -drive file=$(ISO_FILE),format=raw,index=0,media=disk \
	                    -drive file=floppy.img,format=raw,if=ide \
	                    -netdev user,id=n0 -device ne2k_pci,netdev=n0,mac=52:54:00:12:34:56 \
	                    -device intel-hda -device hda-output \
	                    -serial stdio -m 32 -rtc base=localtime

# While working on something: all host tests, and one start with 4 processors where files, pipes, memory, programs,
# signals, TCP and TLS are used at once. About a minute with make -j; the test-qemu groups are for the end.
# For wrong memory accesses, on Linux: make -j test-host HOST_CC="gcc -fsanitize=address,undefined"
test-host: test-fat test-ramfs test-kernel test-aode test-browser test-apps test-shell test-net test-tls

test-quick: test-host iso host-tools
	$$(command -v python3 || echo python) tools/tests/qemu_smp.py stress 4 10

test-fat:
	sh tools/tests/test-fat.sh

# ext2, ext3 and ext4 images made by Linux's tools (needs e2fsprogs)
test-ext4:
	sh tools/tests/test-ext4.sh

test-ramfs:
	sh tools/tests/test-ramfs.sh

# Paths with directories and contiguous pages
test-kernel:
	sh tools/tests/test-kernel.sh

# The desktop's icons, taskbar and settings file
test-aode:
	sh tools/tests/test-aode.sh

# The browser's addresses and pages
test-browser:
	sh tools/tests/test-browser.sh

# Tables, pictures, days, games: what the programs work out
test-apps:
	sh tools/tests/test-apps.sh

# Host-side test of the shell's mv and tree on a FAT image
test-shell:
	sh tools/tests/test-shell.sh

# Host-side unit tests for checksums, DNS and HTTP parsing (set HOST_CC if `cc` is missing)
# Runs a program inside AO OS under QEMU: files, directories, heap (needs QEMU and the cross compiler)
test-qemu: iso host-tools
	sh tools/tests/test-qemu.sh

# The desktop and its programs, used with the mouse and the keyboard under QEMU
test-qemu-aode: iso
	$$(command -v python3 || echo python) tools/tests/qemu_aode.py

# USB keyboard, mouse, sticks and hubs under QEMU, and AO OS started from a stick
test-qemu-usb: iso host-tools
	$$(command -v python3 || echo python) tools/tests/qemu_usb.py

# AO OS started by UEFI firmware from a stick, without a PIT, and installed on an eMMC and an NVMe drive (needs QEMU's edk2 or OVMF)
test-qemu-uefi: iso usb host-tools
	$$(command -v python3 || echo python) tools/tests/qemu_uefi.py

# 1, 2, 4 and 8 processors: all start, programs run at the same time, nothing breaks
test-qemu-smp: iso host-tools
	$$(command -v python3 || echo python) tools/tests/qemu_smp.py

# Memory at the first touch, mappings, what a program may not touch, and the kernel's own protection
test-qemu-memory: iso host-tools
	$$(command -v python3 || echo python) tools/tests/qemu_memory.py

# Computers with 1 to 8 GB: all of it is used, and what needs memory that a device can reach works
test-qemu-big: iso usb host-tools
	$$(command -v python3 || echo python) tools/tests/qemu_big.py

# IPv6: through a router, and between two computers
test-qemu-net: iso host-tools
	$$(command -v python3 || echo python) tools/tests/qemu_net.py

# Switching off and restarting
test-qemu-hardware: iso host-tools
	$$(command -v python3 || echo python) tools/tests/qemu_hardware.py

# Threads, pipes, the handles of children and the C library, with one processor and with four
test-qemu-process: iso host-tools
	$$(command -v python3 || echo python) tools/tests/qemu_process.py

# AO OS on ext4 on ATA, NVMe, eMMC and USB: large files, their speed, and whether others can work while a disk does
test-qemu-disk: iso host-tools
	$$(command -v python3 || echo python) tools/tests/qemu_disk.py

# The IOMMU (VT-d) keeps devices away from memory that is not theirs
test-qemu-iommu: iso usb host-tools
	$$(command -v python3 || echo python) tools/tests/qemu_iommu.py

test-net:
	sh tools/tests/test-net.sh

# Crypto vectors and TLS handshakes against openssl
test-tls:
	sh tools/tests/test-tls.sh

clean:
	rm -rf $(BUILD_DIR) $(ISO_FILE) ao-os-usb.img floppy.img

# Header dependencies generated by -MMD. Must stay at the end: BUILD_DIR has to
# be defined, and the included rules must not become the default goal.
-include $(KERNEL_OBJS:.o=.d) $(LIBAO_OBJS:.o=.d) $(BUILD_DIR)/*.d
