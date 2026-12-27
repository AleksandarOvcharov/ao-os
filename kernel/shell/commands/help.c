/* help: the list of commands. */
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
    terminal_writestring("  netconf  - Show or set IP address, gateway, DNS (netconf help)\n");
    terminal_writestring("  dhcp     - Renew the IP configuration via DHCP\n");
    terminal_writestring("  firewall - What may come in and go out (firewall help)\n");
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
    terminal_writestring("  lsusb    - List USB devices (sticks are at /usb)\n");
    terminal_writestring("  lspci    - List what is in the computer, and the drivers\n");
    terminal_writestring("  volume   - Show or set how loud it is (usage: volume [0-100])\n");
    terminal_writestring("  install  - Install AO OS to disk (install text: without the window)\n");
    terminal_writestring("  ls       - List files (usage: ls [folder])\n");
    terminal_writestring("  cat      - Display file contents (usage: cat <filename>)\n");
    terminal_writestring("  edit     - Edit file (usage: edit <filename>)\n");
    terminal_writestring("  write    - Write to file (usage: write <filename> <content>)\n");
    terminal_writestring("  rm       - Remove file (usage: rm <filename>)\n");
    terminal_writestring("  touch    - Create empty file (usage: touch <filename>)\n");
    terminal_writestring("  mkdir    - Create directory (usage: mkdir <dirname>)\n");
    terminal_writestring("  rmdir    - Remove directory (usage: rmdir <dirname>)\n");
    terminal_writestring("  cd       - Change directory (usage: cd [dirname]; alone: to your files)\n");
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
    terminal_writestring("  keyb     - English or Bulgarian letters (usage: keyb [en|bg], or Alt+Shift)\n");
    terminal_writestring("  neofetch - Display system info with ASCII art\n");
    terminal_writestring("  calc     - Calculator (usage: calc 10 + 3)\n");
    terminal_writestring("  ps       - List running processes\n");
    terminal_writestring("  kill     - Terminate a process (usage: kill <pid>)\n");
    terminal_writestring("  waitpid  - Wait for a process (usage: waitpid <pid>)\n");
    terminal_writestring("  reap     - Clean up finished background processes\n");
    terminal_writestring("  user     - List users (user add <name>, user del <name>)\n");
    terminal_writestring("  passwd   - Change a password (usage: passwd [name])\n");
    terminal_writestring("  logout   - Let somebody else log in\n");
    terminal_writestring("  whoami   - Show who is logged in\n");
    terminal_writestring("  stat     - Show the owner and the mode of a file (usage: stat <name>)\n");
    terminal_writestring("  chmod    - Change who may use a file (usage: chmod 640 <name>)\n");
    terminal_writestring("  chown    - Give a file to a user (usage: chown <user> <name>)\n");
    terminal_writestring("  color    - Change text color (usage: color <foreground>)\n");
    terminal_writestring("  reboot   - Restart the computer\n");
    terminal_writestring("  shutdown - Shutdown the computer\n");
    terminal_writestring("\n");
    terminal_writestring("Executables:\n");
    terminal_writestring("  <name>   - Run <name>.aob from here or from /bin (e.g., paint)\n");
    terminal_writestring("  &        - Append to run it in the background\n");
    
    terminal_writestring("\nFolders:\n");
    terminal_writestring("  /user or /home/<name> your files      /bin programs     /etc settings   /tmp gone after a restart\n");
    terminal_writestring("  /usb  USB sticks      /dev devices      /proc what is running\n");

    terminal_writestring("\nAvailable colors:\n");
    terminal_writestring("  black, blue, green, cyan, red, magenta, brown,\n");
    terminal_writestring("  light_grey, dark_grey, light_blue, light_green,\n");
    terminal_writestring("  light_cyan, light_red, light_magenta, yellow, white\n");
}
