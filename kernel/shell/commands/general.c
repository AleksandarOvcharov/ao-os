/* Small built-ins: help, clear, echo, about, color, sleep, calc, divan. */
#include "commands_internal.h"

void cmd_help(void) {
    uint8_t old_color = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    terminal_setcolor(old_color);
    
    terminal_writestring("AO OS - Available Commands:\n");
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
    
    terminal_writestring("  help     - Display this help message\n");
    terminal_writestring("  clear    - Clear the screen\n");
    terminal_writestring("  aode     - Start the desktop (aode boot on: at every boot)\n");
    terminal_writestring("  echo     - Print text to the screen\n");
    terminal_writestring("  about    - Display OS information\n");
    terminal_writestring("  kernel   - Kernel information (usage: kernel -v or --version)\n");
    terminal_writestring("  sysinfo  - Display system information\n");
    terminal_writestring("  diskinfo - Display disk information\n");
    terminal_writestring("  netstat  - Display network stack status\n");
    terminal_writestring("  ping     - Ping a host (usage: ping <host|ipv4>)\n");
    terminal_writestring("  netconf  - Show IP address, gateway, DNS\n");
    terminal_writestring("  dhcp     - Renew the IP configuration via DHCP\n");
    terminal_writestring("  nslookup - Resolve a hostname (usage: nslookup <host>)\n");
    terminal_writestring("  wget     - HTTP(S) download (usage: wget <url> [file])\n");
    terminal_writestring("  udp-send - Send UDP packet (usage: udp-send <ip> <port> <text>)\n");
    terminal_writestring("  udp-listen - Show last received UDP packet\n");
    terminal_writestring("  tcp-connect - Open a TCP connection (usage: tcp-connect <ip> <port>)\n");
    terminal_writestring("  tcp-send - Send on the open TCP connection (usage: tcp-send <text>)\n");
    terminal_writestring("  tcp-recv - Show data received on the open TCP connection\n");
    terminal_writestring("  tcp-close - Close the open TCP connection\n");
    terminal_writestring("  tcp-status - Show TCP connection state\n");
    terminal_writestring("  sconsole - Serial console status (usage: sconsole --status)\n");
    terminal_writestring("  checkfs  - Display current filesystem type\n");
    terminal_writestring("  mount    - Mount pseudo filesystem (usage: mount <type> <path>)\n");
    terminal_writestring("  umount   - Unmount filesystem (usage: umount <path>)\n");
    terminal_writestring("  mounts   - List mounted filesystems\n");
    terminal_writestring("  install  - Install AO OS to disk\n");
    terminal_writestring("  ls       - List files in filesystem\n");
    terminal_writestring("  cat      - Display file contents (usage: cat <filename>)\n");
    terminal_writestring("  edit     - Edit file (usage: edit <filename>)\n");
    terminal_writestring("  write    - Write to file (usage: write <filename> <content>)\n");
    terminal_writestring("  rm       - Remove file (usage: rm <filename>)\n");
    terminal_writestring("  touch    - Create empty file (usage: touch <filename>)\n");
    terminal_writestring("  mkdir    - Create directory (usage: mkdir <dirname>)\n");
    terminal_writestring("  rmdir    - Remove directory (usage: rmdir <dirname>)\n");
    terminal_writestring("  cd       - Change directory (usage: cd <dirname>)\n");
    terminal_writestring("  pwd      - Print working directory\n");
    terminal_writestring("  cp       - Copy file (usage: cp <src> <dest>)\n");
    terminal_writestring("  mv       - Move file (usage: mv <src> <dest>)\n");
    terminal_writestring("  rename   - Rename file (usage: rename <old> <new>)\n");
    terminal_writestring("  which    - Find command or file (usage: which <name>)\n");
    terminal_writestring("  tree     - Show directory tree\n");
    terminal_writestring("  hexdump  - Hex dump of file (usage: hexdump <filename>)\n");
    terminal_writestring("  wc       - Word/line/char count (usage: wc <filename>)\n");
    terminal_writestring("  head     - Show first N lines (usage: head <filename> [N])\n");
    terminal_writestring("  mem      - Display memory usage information\n");
    terminal_writestring("  uptime   - Display system uptime\n");
    terminal_writestring("  date     - Display current date and time\n");
    terminal_writestring("  sleep    - Wait N seconds (usage: sleep <seconds>)\n");
    terminal_writestring("  history  - Show command history\n");
    terminal_writestring("  neofetch - Display system info with ASCII art\n");
    terminal_writestring("  calc     - Calculator (usage: calc 10 + 3)\n");
    terminal_writestring("  ps       - List running processes\n");
    terminal_writestring("  kill     - Terminate a process (usage: kill <pid>)\n");
    terminal_writestring("  waitpid  - Wait for a process (usage: waitpid <pid>)\n");
    terminal_writestring("  reap     - Clean up finished background processes\n");
    terminal_writestring("  color    - Change text color (usage: color <foreground>)\n");
    terminal_writestring("  reboot   - Restart the computer\n");
    terminal_writestring("  shutdown - Shutdown the computer\n");
    terminal_writestring("\n");
    terminal_writestring("Executables:\n");
    terminal_writestring("  *.aob    - Run AOB executable (e.g., hello.aob)\n");
    terminal_writestring("  &        - Append to *.aob to run in background\n");
    
    terminal_writestring("\nAvailable colors:\n");
    terminal_writestring("  black, blue, green, cyan, red, magenta, brown,\n");
    terminal_writestring("  light_grey, dark_grey, light_blue, light_green,\n");
    terminal_writestring("  light_cyan, light_red, light_magenta, yellow, white\n");
}

void cmd_aode(const char* args) {
    if (strcmp(args, "boot on") == 0 || strcmp(args, "boot off") == 0) {
        int on = args[6] == 'n';
        if (aode_set_boot(on) != 0) terminal_writestring("Could not write /aode.cfg\n");
        else terminal_writestring(on ? "The desktop will start at boot.\n" : "The desktop will not start at boot.\n");
    } else if (strcmp(args, "exit") == 0) {
        if (aode_active()) aode_quit();
        else terminal_writestring("The desktop is not running.\n");
    } else if (*args) {
        terminal_writestring("Usage: aode [exit|boot on|boot off]\n");
    } else if (aode_active()) {
        terminal_writestring("The desktop is already running.\n");
    } else if (aode_start() != 0) {
        terminal_writestring("The desktop needs a graphics mode and about 1 MB of free memory.\n");
    }
}

void cmd_clear(void) {
    terminal_clear();
}

void cmd_echo(const char* args) {
    if (args && *args) {
        terminal_writestring(args);
        terminal_writestring("\n");
    }
}

void cmd_about(void) {
    uint8_t title_color = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    uint8_t normal_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    uint8_t highlight_color = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
    
    terminal_setcolor(title_color);
    terminal_writestring("========================================\n");
    terminal_writestring("  AO OS - Aleksandar Ovcharov's OS\n");
    terminal_writestring("========================================\n");
    
    terminal_setcolor(normal_color);
    terminal_writestring("Version: ");
    terminal_setcolor(highlight_color);
    terminal_writestring(KERNEL_VERSION_STRING "\n");
    
    terminal_setcolor(normal_color);
    terminal_writestring("Architecture: ");
    terminal_setcolor(highlight_color);
#if defined(__x86_64__) || defined(__LP64__)
    terminal_writestring("x86_64 (64-bit)\n");
#else
    terminal_writestring("x86 (32-bit)\n");
#endif
    
    terminal_setcolor(normal_color);
    terminal_writestring("Author: ");
    terminal_setcolor(highlight_color);
    terminal_writestring("Aleksandar Ovcharov\n");
    
    terminal_setcolor(normal_color);
    terminal_writestring("\n");
    terminal_writestring("A simple operating system written in\n");
    terminal_writestring("C and Assembly for educational purposes.\n");
    
    terminal_setcolor(title_color);
    terminal_writestring("========================================\n");
    
    terminal_setcolor(normal_color);
}

static enum vga_color parse_color(const char* color_name) {
    if (strcmp(color_name, "black") == 0) return VGA_COLOR_BLACK;
    if (strcmp(color_name, "blue") == 0) return VGA_COLOR_BLUE;
    if (strcmp(color_name, "green") == 0) return VGA_COLOR_GREEN;
    if (strcmp(color_name, "cyan") == 0) return VGA_COLOR_CYAN;
    if (strcmp(color_name, "red") == 0) return VGA_COLOR_RED;
    if (strcmp(color_name, "magenta") == 0) return VGA_COLOR_MAGENTA;
    if (strcmp(color_name, "brown") == 0) return VGA_COLOR_BROWN;
    if (strcmp(color_name, "light_grey") == 0) return VGA_COLOR_LIGHT_GREY;
    if (strcmp(color_name, "dark_grey") == 0) return VGA_COLOR_DARK_GREY;
    if (strcmp(color_name, "light_blue") == 0) return VGA_COLOR_LIGHT_BLUE;
    if (strcmp(color_name, "light_green") == 0) return VGA_COLOR_LIGHT_GREEN;
    if (strcmp(color_name, "light_cyan") == 0) return VGA_COLOR_LIGHT_CYAN;
    if (strcmp(color_name, "light_red") == 0) return VGA_COLOR_LIGHT_RED;
    if (strcmp(color_name, "light_magenta") == 0) return VGA_COLOR_LIGHT_MAGENTA;
    if (strcmp(color_name, "yellow") == 0) return VGA_COLOR_LIGHT_BROWN;
    if (strcmp(color_name, "white") == 0) return VGA_COLOR_WHITE;
    return VGA_COLOR_LIGHT_GREY;
}

void cmd_color(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: color <foreground>\n");
        terminal_writestring("Example: color light_green\n");
        return;
    }
    
    char fg_name[32] = {0};
    int i = 0;
    
    while (args[i] && args[i] != ' ' && i < 31) {
        fg_name[i] = args[i];
        i++;
    }
    fg_name[i] = '\0';
    
    enum vga_color fg = parse_color(fg_name);
    
    shell_set_color(vga_entry_color(fg, VGA_COLOR_BLACK));
    terminal_writestring("Color changed successfully!\n");
}

// ═══════════════════════════════════════════════════════════════════
// sleep — wait N seconds
// ═══════════════════════════════════════════════════════════════════

void cmd_sleep(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: sleep <seconds>\n");
        return;
    }

    int secs = 0;
    int i = 0;
    while (args[i] >= '0' && args[i] <= '9') {
        secs = secs * 10 + (args[i] - '0');
        i++;
    }

    if (secs <= 0 || secs > 3600) {
        terminal_writestring("Usage: sleep <seconds> (1-3600)\n");
        return;
    }

    timer_wait((uint32_t)secs * TIMER_HZ);
}

// ═══════════════════════════════════════════════════════════════════
// calc — simple integer calculator
// ═══════════════════════════════════════════════════════════════════

void cmd_calc(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: calc <expr>  (e.g. calc 10 + 3)\n");
        terminal_writestring("Operators: + - * / %\n");
        return;
    }

    // Parse: number op number
    int i = 0;
    int neg1 = 0;

    // Skip spaces
    while (args[i] == ' ') i++;
    if (args[i] == '-') { neg1 = 1; i++; }

    long a = 0;
    if (args[i] < '0' || args[i] > '9') {
        terminal_writestring("Error: Expected number\n");
        return;
    }
    while (args[i] >= '0' && args[i] <= '9') { a = a * 10 + (args[i] - '0'); i++; }
    if (neg1) a = -a;

    while (args[i] == ' ') i++;

    char op = args[i++];
    if (op != '+' && op != '-' && op != '*' && op != '/' && op != '%') {
        terminal_writestring("Error: Unknown operator '");
        terminal_putchar(op);
        terminal_writestring("'\n");
        return;
    }

    while (args[i] == ' ') i++;
    int neg2 = 0;
    if (args[i] == '-') { neg2 = 1; i++; }

    long b = 0;
    if (args[i] < '0' || args[i] > '9') {
        terminal_writestring("Error: Expected number\n");
        return;
    }
    while (args[i] >= '0' && args[i] <= '9') { b = b * 10 + (args[i] - '0'); i++; }
    if (neg2) b = -b;

    long result;
    switch (op) {
        case '+': result = a + b; break;
        case '-': result = a - b; break;
        case '*': result = a * b; break;
        case '/':
            if (b == 0) { terminal_writestring("Error: Division by zero\n"); return; }
            result = a / b;
            break;
        case '%':
            if (b == 0) { terminal_writestring("Error: Division by zero\n"); return; }
            result = a % b;
            break;
        default: return;
    }

    uint8_t val = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
    uint8_t lbl = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    terminal_setcolor(lbl);
    terminal_writestring("= ");
    terminal_setcolor(val);

    if (result < 0) {
        terminal_putchar('-');
        result = -result;
    }
    print_uint32((uint32_t)result);

    terminal_setcolor(lbl);
    terminal_writestring("\n");
}

void cmd_divan(void) {
    terminal_writestring("Ne\n");
    terminal_writestring("Ne\n");
    terminal_writestring("Ne\n");
    terminal_writestring("Ne\n");
    terminal_writestring("Ne\n");
    terminal_writestring("Ne\n");
    terminal_writestring("Ne\n");
    terminal_writestring("Ne\n");
    terminal_writestring("Ne\n");
    terminal_writestring("Ne\n");
}
