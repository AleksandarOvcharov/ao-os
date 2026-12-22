#ifndef COMMANDS_INTERNAL_H
#define COMMANDS_INTERNAL_H

/* Private to kernel/shell/commands/. */

#include "commands.h"
#include "vga.h"
#include "system.h"
#include "string.h"
#include "version.h"
#include "memory.h"
#include "pmm.h"
#include "timer.h"
#include "cpu.h"
#include "shell.h"
#include "ata.h"
#include "serial.h"
#include "fs.h"
#include "editor.h"
#include "installer.h"
#include "keyboard.h"
#include "aob.h"
#include "rtc.h"
#include "net.h"
#include "process.h"
#include "aode.h"

// ═══════════════════════════════════════════════════════════════════
// history — show command history
// ═══════════════════════════════════════════════════════════════════

extern char history[10][256];

extern int history_count;

#define WGET_PRINT_LIMIT 8192

typedef struct {
    int save;
    char* buf;
    uint32_t cap, len;
    uint32_t printed;
    int truncated;
} wget_ctx_t;

void cmd_color(const char* args);
void print_uint32(uint32_t n);
void print_size(size_t bytes);
void print_2digit(uint8_t val);
void put_u32(uint32_t n);
void put_ip(uint32_t ip);
void put_mac(const uint8_t* m);
void print_hex16(uint16_t v);
void print_ip_addr(uint32_t ip);

#endif
