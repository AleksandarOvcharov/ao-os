# Commands

The commands that are part of the shell. `help` shows a short version inside AO OS. Programs such as `grep` and `play` are in
the [user guide](USER_GUIDE.md#programs).

`<name>` must be given, `[name]` can be left out.

## Files and folders

| Command | What it does |
|---------|--------------|
| `ls [folder]` | lists files and folders |
| `cd [folder]` | changes the folder; alone it goes to your files |
| `pwd` | shows the current folder |
| `tree` | shows all folders below this one |
| `cat <file>` | shows a file |
| `head <file> [N]` | shows the first N lines |
| `wc <file>` | counts lines, words and characters |
| `hexdump <file>` | shows the bytes |
| `edit <file>` | opens the text editor: Ctrl+S saves, Esc saves and leaves |
| `write <file> <text>` | writes one line into a file |
| `touch <file>` | creates an empty file |
| `cp <from> <to>` | copies a file |
| `mv <from> <to>` | moves a file |
| `rename <old> <new>` | gives a file or folder another name |
| `rm <file>` | deletes a file |
| `mkdir <folder>`, `rmdir <folder>` | creates a folder, deletes an empty one |
| `which <name>` | says where a command or program is |

## Users and permissions (ext4 only)

| Command | What it does |
|---------|--------------|
| `user [add <name> \| del <name>]` | lists, adds or removes users |
| `passwd [name]` | changes a password |
| `whoami` | who is logged in |
| `logout` | lets somebody else log in |
| `stat <name>` | the owner and mode of a file |
| `chmod <mode> <name>` | changes who may use a file, as in `chmod 640 notes.txt` |
| `chown <user> <name>` | gives a file to a user |

## Programs

| Command | What it does |
|---------|--------------|
| `<name>` or `<name>.aob` | runs a program from this folder or from `/bin` |
| `<name> &` | runs it in the background |
| `<command> \| <program>` | sends the output of one into the other |
| `ps` | lists what runs |
| `kill <pid>` | ends a program |
| `waitpid <pid>` | waits until a program has ended |
| `reap` | clears away background programs that have ended |

## Network

| Command | What it does |
|---------|--------------|
| `netconf` | shows the addresses; `netconf help` says how to set them |
| `dhcp` | asks for an address again |
| `firewall` | shows the rules; `firewall help` says how to change them |
| `ping <host>` | asks a computer to answer |
| `nslookup <host>` | looks up a name |
| `wget <url> [file]` | fetches a page or file over HTTP or HTTPS |
| `netstat` | the state of the network card and the network |
| `tcp-connect <host> <port>`, `tcp-send <text>`, `tcp-recv`, `tcp-status`, `tcp-close` | tries out one TCP connection by hand |
| `udp-send <ip> <port> <text>`, `udp-listen` | sends a UDP packet; shows the last one received |

`ping`, `nslookup`, `wget` and `tcp-connect` work with IPv4 and IPv6. More in [NETWORK.md](NETWORK.md).

## Disks

| Command | What it does |
|---------|--------------|
| `install [text]` | opens the installer, see [INSTALL.md](INSTALL.md). `text`: asks in the terminal |
| `checkfs` | says which filesystem is in use |
| `diskinfo` | the state of the disk controller |
| `mounts` | lists what is mounted where |
| `mount <proc\|dev\|ramfs\|root> <path>`, `umount <path>` | mounts one of the built-in filesystems, until the next restart |

## The computer

| Command | What it does |
|---------|--------------|
| `aode` | starts the desktop; `aode exit`, `aode boot on`, `aode boot off` |
| `sysinfo`, `neofetch` | processor, memory, version |
| `mem` | how much memory is used |
| `uptime`, `date` | how long it runs; date and time |
| `lspci`, `lsusb` | devices, and which driver has each |
| `volume [0-100]` | shows or sets how loud it is |
| `about`, `kernel -v` | about AO OS; the version |
| `sconsole --status` | the state of the serial port |
| `reboot`, `shutdown` | restarts, switches off |

## The shell

| Command | What it does |
|---------|--------------|
| `help` | lists the commands |
| `clear` | empties the screen |
| `echo <text>` | prints text |
| `history` | the last commands |
| `color <name>` | changes the text color |
| `keyb [en\|bg]` | English or Bulgarian letters |
| `calc 10 + 3` | calculates |
| `sleep <seconds>` | waits, up to an hour |

Colors: black, blue, green, cyan, red, magenta, brown, light_grey, dark_grey, light_blue, light_green, light_cyan,
light_red, light_magenta, yellow, white.
