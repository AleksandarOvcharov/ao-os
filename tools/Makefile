CC = gcc
CFLAGS = -Wall -Wextra -O2

all: aobcompile

aobcompile: aobcompile.c ../include/aob.h
	$(CC) $(CFLAGS) -o aobcompile aobcompile.c

clean:
	rm -f aobcompile aobcompile.exe

.PHONY: all clean
