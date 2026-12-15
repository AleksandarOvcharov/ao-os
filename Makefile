# AO OS Makefile

AS = nasm
CC = x86_64-elf-gcc
LD = x86_64-elf-gcc
OBJCOPY = x86_64-elf-objcopy

ASFLAGS_ELF = -f elf64
ASFLAGS_BIN = -f bin
CFLAGS  = -std=gnu99 -ffreestanding -O2 -Wall -Wextra -Iinclude \
          -I$(KERNEL_DIR)/drivers/include \
          -mno-red-zone -mcmodel=kernel -mno-sse -mno-mmx -mno-sse2 \
          -fno-pie -MMD -MP
LDFLAGS = -T linker.ld -ffreestanding -O2 -nostdlib -no-pie -lgcc

# Pull in auto-generated header dependencies
-include $(BUILD_DIR)/*.d

BUILD_DIR      = build
BOOT_DIR       = boot
BOOTLOADER_DIR = bootloader
KERNEL_DIR     = kernel
DRIVERS_DIR    = $(KERNEL_DIR)/drivers

# Output — raw bootable disk image named .iso for familiarity
ISO_FILE = ao-os.iso

BOOT_OBJ = $(BUILD_DIR)/boot.o $(BUILD_DIR)/interrupt.o $(BUILD_DIR)/gdt_asm.o
KERNEL_OBJS = \
    $(BUILD_DIR)/kernel.o \
    $(BUILD_DIR)/vga.o \
    $(BUILD_DIR)/terminal.o \
    $(BUILD_DIR)/keyboard.o \
    $(BUILD_DIR)/scancode.o \
    $(BUILD_DIR)/string.o \
    $(BUILD_DIR)/shell.o \
    $(BUILD_DIR)/commands.o \
    $(BUILD_DIR)/netcmds.o \
    $(BUILD_DIR)/system.o \
    $(BUILD_DIR)/version.o \
    $(BUILD_DIR)/panic.o \
    $(BUILD_DIR)/memory.o \
    $(BUILD_DIR)/idt.o \
    $(BUILD_DIR)/timer.o \
    $(BUILD_DIR)/cpu.o \
    $(BUILD_DIR)/klog.o \
    $(BUILD_DIR)/serial.o \
    $(BUILD_DIR)/pci.o \
    $(BUILD_DIR)/ata.o \
    $(BUILD_DIR)/block_cache.o \
    $(BUILD_DIR)/net.o \
    $(BUILD_DIR)/net_util.o \
    $(BUILD_DIR)/ne2000.o \
    $(BUILD_DIR)/arp.o \
    $(BUILD_DIR)/ip.o \
    $(BUILD_DIR)/icmp.o \
    $(BUILD_DIR)/udp.o \
    $(BUILD_DIR)/dhcp.o \
    $(BUILD_DIR)/dns.o \
    $(BUILD_DIR)/tcp.o \
    $(BUILD_DIR)/http.o \
    $(BUILD_DIR)/ramfs.o \
    $(BUILD_DIR)/fat.o \
    $(BUILD_DIR)/vfs.o \
    $(BUILD_DIR)/fs.o \
    $(BUILD_DIR)/editor.o \
    $(BUILD_DIR)/installer.o \
    $(BUILD_DIR)/aob.o \
    $(BUILD_DIR)/elf.o \
    $(BUILD_DIR)/syscall.o \
    $(BUILD_DIR)/rtc.o \
    $(BUILD_DIR)/exception.o \
    $(BUILD_DIR)/gdt.o \
    $(BUILD_DIR)/pmm.o \
    $(BUILD_DIR)/vmm.o \
    $(BUILD_DIR)/process.o \
    $(BUILD_DIR)/pipe.o

KERNEL_ELF  = $(BUILD_DIR)/ao-os.elf
KERNEL_BIN  = $(BUILD_DIR)/ao-os.bin
STAGE1_BIN  = $(BUILD_DIR)/stage1.bin
STAGE2_BIN  = $(BUILD_DIR)/stage2.bin
DISK_IMG    = $(BUILD_DIR)/ao-os.img

# Host compiler for the tools in tools/ (override: make HOST_CC=cc)
HOST_CC ?= gcc

.PHONY: all clean run run-disk iso test-fat test-net host-tools

all: iso

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# ── Bootloader ─────────────────────────────────────────────────────────────

$(STAGE1_BIN): $(BOOTLOADER_DIR)/stage1.asm | $(BUILD_DIR)
	$(AS) $(ASFLAGS_BIN) $< -o $@

$(STAGE2_BIN): $(BOOTLOADER_DIR)/stage2.asm | $(BUILD_DIR)
	$(AS) $(ASFLAGS_BIN) $< -o $@

# ── Kernel ELF objects ─────────────────────────────────────────────────────

$(BUILD_DIR)/boot.o: $(BOOT_DIR)/boot.asm | $(BUILD_DIR)
	$(AS) $(ASFLAGS_ELF) $< -o $@

$(BUILD_DIR)/interrupt.o: $(BOOT_DIR)/interrupt.asm | $(BUILD_DIR)
	$(AS) $(ASFLAGS_ELF) $< -o $@

$(BUILD_DIR)/gdt_asm.o: $(BOOT_DIR)/gdt.asm | $(BUILD_DIR)
	$(AS) $(ASFLAGS_ELF) $< -o $@

$(BUILD_DIR)/kernel.o: $(KERNEL_DIR)/kernel.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

# ── Display driver ─────────────────────────────────────────────────────────

$(BUILD_DIR)/vga.o: $(DRIVERS_DIR)/display/vga.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/terminal.o: $(DRIVERS_DIR)/display/terminal.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

# ── Input driver ───────────────────────────────────────────────────────────

$(BUILD_DIR)/keyboard.o: $(DRIVERS_DIR)/input/keyboard.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/scancode.o: $(DRIVERS_DIR)/input/scancode.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

# ── Storage driver ─────────────────────────────────────────────────────────

$(BUILD_DIR)/pci.o: $(DRIVERS_DIR)/pci/pci.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/ata.o: $(DRIVERS_DIR)/storage/ata.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/block_cache.o: $(DRIVERS_DIR)/storage/block_cache.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

# ── Serial driver ──────────────────────────────────────────────────────────

$(BUILD_DIR)/serial.o: $(DRIVERS_DIR)/serial/serial.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

# ── Time drivers ───────────────────────────────────────────────────────────

$(BUILD_DIR)/timer.o: $(DRIVERS_DIR)/time/timer.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/rtc.o: $(DRIVERS_DIR)/time/rtc.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

# ── Kernel subsystems ─────────────────────────────────────────────────────

$(BUILD_DIR)/string.o: $(KERNEL_DIR)/lib/string.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/shell.o: $(KERNEL_DIR)/shell.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/commands.o: $(KERNEL_DIR)/shell/commands.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/netcmds.o: $(KERNEL_DIR)/shell/netcmds.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/system.o: $(KERNEL_DIR)/system/system.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/version.o: $(KERNEL_DIR)/version.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/panic.o: $(KERNEL_DIR)/panic.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/memory.o: $(KERNEL_DIR)/memory/memory.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/idt.o: $(KERNEL_DIR)/idt.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/cpu.o: $(KERNEL_DIR)/cpu.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/klog.o: $(KERNEL_DIR)/klog.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/ramfs.o: $(KERNEL_DIR)/fs/ramfs.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/fat12.o: $(KERNEL_DIR)/fs/fat12.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/fat.o: $(KERNEL_DIR)/fs/fat.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/fs.o: $(KERNEL_DIR)/fs/fs.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/vfs.o: $(KERNEL_DIR)/fs/vfs.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/editor.o: $(KERNEL_DIR)/editor/editor.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/installer.o: $(KERNEL_DIR)/installer/installer.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/aob.o: $(KERNEL_DIR)/aob/aob.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/elf.o: $(KERNEL_DIR)/exec/elf.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

# Every kernel/net/*.c compiles to build/<name>.o
$(BUILD_DIR)/%.o: $(KERNEL_DIR)/net/%.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/syscall.o: $(KERNEL_DIR)/syscall.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/exception.o: $(KERNEL_DIR)/exception.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/gdt.o: $(KERNEL_DIR)/gdt.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/pmm.o: $(KERNEL_DIR)/memory/pmm.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/vmm.o: $(KERNEL_DIR)/memory/vmm.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/process.o: $(KERNEL_DIR)/process/process.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

# ── IPC ────────────────────────────────────────────────────────────────────

$(BUILD_DIR)/pipe.o: $(KERNEL_DIR)/ipc/pipe.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

# ── Link kernel binary ──────────────────────────────────────────────────────

$(KERNEL_ELF): $(BOOT_OBJ) $(KERNEL_OBJS)
	$(LD) $(LDFLAGS) -o $@ $^

$(KERNEL_BIN): $(KERNEL_ELF)
	$(OBJCOPY) -O binary $< $@

# ── Assemble disk image ────────────────────────────────────────────────────
# Layout:
#   sector 0        : stage1 (MBR)
#   sectors 1-4     : stage2
#   sectors 5+      : kernel flat binary

$(DISK_IMG): $(STAGE1_BIN) $(STAGE2_BIN) $(KERNEL_BIN) | $(BUILD_DIR)
	@KSECS=$$(( ($$(wc -c < $(KERNEL_BIN)) + 511) / 512 )); \
	 echo "Kernel: $$KSECS sectors ($$(wc -c < $(KERNEL_BIN)) bytes)"
	dd if=/dev/zero of=$@ bs=512 count=131072 2>/dev/null
	dd if=$(STAGE1_BIN) of=$@ bs=512 seek=0 conv=notrunc 2>/dev/null
	dd if=$(STAGE2_BIN) of=$@ bs=512 seek=1 conv=notrunc 2>/dev/null
	dd if=$(KERNEL_BIN) of=$@ bs=512 seek=5 conv=notrunc 2>/dev/null

# ── Copy disk image to .iso (raw bootable image, .iso extension) ────────────
$(ISO_FILE): $(DISK_IMG)
	cp $< $@
	@echo "ISO built: $@"

iso: $(ISO_FILE)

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

host-tools: $(BUILD_DIR)/mkfs-ao $(BUILD_DIR)/fsck-ao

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

# Host-side unit tests for checksums, DNS and HTTP parsing (set HOST_CC if `cc` is missing)
test-net:
	sh tools/tests/test-net.sh

clean:
	rm -rf $(BUILD_DIR) $(ISO_FILE) floppy.img
