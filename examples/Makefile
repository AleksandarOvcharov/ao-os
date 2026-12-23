# AO OS example programs: C against ../include/ao.h, built into .aob files.

CC = x86_64-elf-gcc
CFLAGS = -std=gnu99 -Wall -Wextra -ffreestanding -O2 -nostdlib -mno-red-zone -mno-sse -I../include \
         -fpie -pie -fvisibility=hidden -e _start -Wl,--no-dynamic-linker -Wl,-z,max-page-size=4096
AOBCOMPILE = ../build/aobcompile

AOBS = $(patsubst %.c,%.aob,$(wildcard *.c))

.PHONY: all clean

all: $(AOBS)

# The linked file is only an intermediate step on the host; AO OS runs the .aob.
%.aob: %.c ../include/ao.h $(AOBCOMPILE)
	$(CC) $(CFLAGS) -o $*.out $<
	$(AOBCOMPILE) $*.out $@ $*
	rm -f $*.out

$(AOBCOMPILE):
	$(MAKE) -C .. build/aobcompile

clean:
	rm -f *.aob *.out *.bin *.elf
