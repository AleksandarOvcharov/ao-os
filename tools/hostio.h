/* Portable 64-bit file positioning for the host tools (Linux, macOS, MinGW). */
#ifndef HOSTIO_H
#define HOSTIO_H
#ifndef _FILE_OFFSET_BITS
#define _FILE_OFFSET_BITS 64
#endif
#include <stdio.h>
#include <stdint.h>

#ifdef _WIN32
#define host_seek(f, off, whence) fseeko64((f), (int64_t)(off), (whence))
#define host_tell(f) ((int64_t)ftello64(f))
#else
#define host_seek(f, off, whence) fseeko((f), (off_t)(off), (whence))
#define host_tell(f) ((int64_t)ftello(f))
#endif
#endif
