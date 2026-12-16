# Makefile for AO-OS C Examples
# Compiles C programs to raw binaries and AOB executables

CC = x86_64-elf-gcc
CFLAGS = -std=c99 -ffreestanding -O2 -nostdlib -fno-builtin -fno-stack-protector -fno-pic \
         -mno-red-zone -mcmodel=kernel -mno-sse -mno-mmx -mno-sse2 -I../include
LDFLAGS = -nostdlib -Wl,--oformat=binary -Wl,-Ttext=0x200000

AOBCOMPILE = ../tools/aobcompile

# Source files. The network programs are built as ELF only.
ELF_SOURCES = httpd.c fetch.c udpecho.c
SOURCES = $(filter-out $(ELF_SOURCES),$(wildcard *.c))
ELFS = $(ELF_SOURCES:.c=.elf)
BINARIES = $(SOURCES:.c=.bin)
AOBS = $(SOURCES:.c=.aob)

.PHONY: all clean bin aob elf

all: bin aob elf

elf: $(ELFS)

bin: $(BINARIES)

aob: $(AOBS)

%.elf: %.c ../include/ao.h
	$(CC) -std=gnu99 -Wall -Wextra -ffreestanding -O2 -nostdlib -mno-red-zone -mno-sse \
	      -I../include -e _start -s -Wl,-z,max-page-size=4096 -o $@ $<

%.bin: %.c ../include/ao.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $<

%.aob: %.bin
	$(AOBCOMPILE) $< $@ "$(basename $<)"

clean:
	rm -f *.bin *.aob *.elf *.o

help:
	@echo "AO-OS C Examples Build System"
	@echo ""
	@echo "Targets:"
	@echo "  all     - Build both .bin and .aob files (default), plus the .elf programs"
	@echo "  bin     - Build only .bin files"
	@echo "  aob     - Build only .aob files (requires .bin first)"
	@echo "  elf     - Build the network programs (httpd, fetch, udpecho)"
	@echo "  clean   - Remove all built files"
	@echo ""
	@echo "Usage:"
	@echo "  make          # Build everything"
	@echo "  make bin      # Build raw binaries"
	@echo "  make aob      # Build AOB executables"
	@echo "  make clean    # Clean build files"
