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

BOOT_OBJ = $(BUILD_DIR)/boot.o $(BUILD_DIR)/interrupt.o $(BUILD_DIR)/gdt_asm.o

# Every .c file under kernel/ is part of the kernel; its object mirrors the
# path under build/.
C_SRCS = $(wildcard $(KERNEL_DIR)/*/*.c $(KERNEL_DIR)/*/*/*.c $(KERNEL_DIR)/*/*/*/*.c)
KERNEL_OBJS = $(C_SRCS:%.c=$(BUILD_DIR)/%.o) $(BUILD_DIR)/apps_data.o

# The programs every installation gets: apps/*.c, built into .aob files and carried inside the kernel
APP_CFLAGS = -std=gnu99 -Wall -Wextra -ffreestanding -O2 -nostdlib -mno-red-zone -mno-sse -fno-pie -no-pie \
             -Iinclude -e _start -Wl,-Ttext-segment=0x200000 -Wl,-z,max-page-size=4096
# These open a window on the desktop; the others run in its terminal
WINDOW_APPS = browser files notepad paint settings snake
# browser.c has more files, and the kernel's HTTP parsers
SRCS_browser = $(wildcard apps/browser/*.c) $(addprefix $(KERNEL_DIR)/net/http/,url.c headers.c body.c) $(KERNEL_DIR)/lib/string.c
APP_AOBS = $(patsubst apps/%.c,$(BUILD_DIR)/apps/%.aob,$(sort $(wildcard apps/*.c)))

KERNEL_ELF  = $(BUILD_DIR)/ao-os.elf
KERNEL_BIN  = $(BUILD_DIR)/ao-os.bin
STAGE1_BIN  = $(BUILD_DIR)/stage1.bin
STAGE2_BIN  = $(BUILD_DIR)/stage2.bin
DISK_IMG    = $(BUILD_DIR)/ao-os.img

# Host compiler for the tools in tools/ (override: make HOST_CC=cc)
HOST_CC ?= gcc

.PHONY: all clean run run-disk iso usb test-fat test-net test-kernel test-aode test-ramfs test-browser test-shell test-tls test-qemu test-qemu-aode test-qemu-usb test-qemu-uefi test-qemu-iommu host-tools

all: iso

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# ── Bootloader ─────────────────────────────────────────────────────────────

$(STAGE1_BIN): $(BOOTLOADER_DIR)/stage1.asm include/bootlayout.h | $(BUILD_DIR)
	$(AS) $(ASFLAGS_BIN) -I$(BOOTLOADER_DIR)/ -DSTAGE2_SECS=$(STAGE2_SECS) $< -o $@

$(STAGE2_BIN): $(BOOTLOADER_DIR)/stage2.asm $(wildcard $(BOOTLOADER_DIR)/stage2/*.asm) $(KERNEL_BIN) include/bootlayout.h | $(BUILD_DIR)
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

$(BUILD_DIR)/gdt_asm.o: $(BOOT_DIR)/gdt.asm | $(BUILD_DIR)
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
	    $< $(KERNEL_DIR)/fs/fat/*.c $(DRIVERS_DIR)/storage/block_cache.c $(KERNEL_DIR)/lib/string.c -o $@

ao-os-usb.img: $(DISK_IMG) $(STAGE1_BIN) $(BUILD_DIR)/bootx64.efi $(BUILD_DIR)/mkfs-ao $(BUILD_DIR)/mkusb
	cp $(DISK_IMG) $@
	$(BUILD_DIR)/mkfs-ao -F 16 -n "AO OS" -R 2048 --keep-reserved -q $@
	$(BUILD_DIR)/mkusb $@ $(STAGE1_BIN) $(BUILD_DIR)/bootx64.efi

usb: ao-os-usb.img

# ── Run targets ────────────────────────────────────────────────────────────

run: iso
	qemu-system-x86_64 -drive file=$(ISO_FILE),format=raw,index=0,media=disk \
	                    -netdev user,id=n0 -device ne2k_pci,netdev=n0,mac=52:54:00:12:34:56 \
	                    -serial stdio -m 32

# AO OS's own FAT formatter / checker (no dosfstools needed)
$(BUILD_DIR)/mkfs-ao: tools/mkfs-ao.c tools/hostio.h | $(BUILD_DIR)
	$(HOST_CC) -std=gnu99 -Wall -Wextra -O2 $< -o $@

$(BUILD_DIR)/fsck-ao: tools/fsck-ao.c tools/hostio.h | $(BUILD_DIR)
	$(HOST_CC) -std=gnu99 -Wall -Wextra -O2 $< -o $@

$(BUILD_DIR)/aobcompile: tools/aobcompile.c | $(BUILD_DIR)
	$(HOST_CC) -std=gnu99 -Wall -Wextra -O2 $< -o $@

$(BUILD_DIR)/mkapps: tools/mkapps.c | $(BUILD_DIR)
	$(HOST_CC) -std=gnu99 -Wall -Wextra -O2 $< -o $@

$(BUILD_DIR)/apps/browser.aob: $(SRCS_browser) apps/browser/browser.h $(KERNEL_DIR)/net/http/http_parse.h

$(BUILD_DIR)/apps/%.aob: apps/%.c apps/lines.h include/ao.h include/aoui.h $(BUILD_DIR)/aobcompile
	@mkdir -p $(@D)
	$(CC) $(APP_CFLAGS) -o $(BUILD_DIR)/apps/$*.out $< $(SRCS_$*)
	$(BUILD_DIR)/aobcompile $(if $(filter $*,$(WINDOW_APPS)),-w) $(BUILD_DIR)/apps/$*.out $@ $* > /dev/null

$(BUILD_DIR)/apps_data.c: $(APP_AOBS) $(BUILD_DIR)/mkapps
	$(BUILD_DIR)/mkapps $@ $(APP_AOBS)

$(BUILD_DIR)/apps_data.o: $(BUILD_DIR)/apps_data.c
	$(CC) $(CFLAGS) -c $< -o $@

host-tools: $(BUILD_DIR)/mkfs-ao $(BUILD_DIR)/fsck-ao $(BUILD_DIR)/aobcompile

floppy.img: $(BUILD_DIR)/mkfs-ao
	@echo "Creating floppy.img..."
	dd if=/dev/zero of=floppy.img bs=512 count=2880 2>/dev/null
	$(BUILD_DIR)/mkfs-ao -F 12 -n AOFLOPPY -q floppy.img

run-disk: iso floppy.img
	qemu-system-x86_64 -drive file=$(ISO_FILE),format=raw,index=0,media=disk \
	                    -drive file=floppy.img,format=raw,if=ide \
	                    -netdev user,id=n0 -device ne2k_pci,netdev=n0,mac=52:54:00:12:34:56 \
	                    -serial stdio -m 32

test-fat:
	sh tools/tests/test-fat.sh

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

# AO OS started by UEFI firmware from a stick, without a PIT, and installed on an eMMC (needs QEMU's edk2 or OVMF)
test-qemu-uefi: iso usb host-tools
	$$(command -v python3 || echo python) tools/tests/qemu_uefi.py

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
-include $(KERNEL_OBJS:.o=.d) $(BUILD_DIR)/*.d
