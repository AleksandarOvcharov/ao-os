# User guide

How to use AO OS once it runs. To build it, see [BUILD.md](BUILD.md). To put it on a disk or a laptop, see
[INSTALL.md](INSTALL.md).

- [First start](#first-start)
- [The command line](#the-command-line)
- [Folders](#folders)
- [Programs](#programs)
- [The desktop](#the-desktop)
- [USB sticks](#usb-sticks)
- [Services](#services)
- [Users and permissions](#users-and-permissions)
- [Settings files](#settings-files)

## First start

The boot menu works with the arrows and Enter, or with the mouse:

| Entry | What it does |
|-------|--------------|
| Command line | starts the shell |
| Desktop | starts AODE |
| Install AO OS | opens the installer, which **erases** the disk you choose |
| Screen | the resolution, from 1920x1080 down to 640x480. Left and right change it, Enter restarts with it. It is kept for the next starts |

If you press nothing, it starts by itself after five seconds: the desktop if it is set to start at boot, otherwise the command
line. A key or a click stops the clock. If there are users, they log in after the menu.

On a computer with UEFI the screen's own resolution is used, and the menu has no "Screen". If a screen on a BIOS computer shows
nothing, press a key from 1 (1920x1080) to 5 (640x480) a few times while the computer starts: it is for that start only.
Without a graphics mode there is no menu, and the command line starts.

Then the shell appears:

```
AO-OS:/user>
```

Try `help`, `neofetch`, `ls /bin` and `aode`.

**Your files are only kept after `install`.** A freshly built image has no filesystem, so everything lives in memory and is
gone after a restart. `checkfs` says `ramfs` in that case.

## The command line

Type a command and press Enter. All of them are in [COMMANDS.md](COMMANDS.md).

| Key | What it does |
|-----|--------------|
| Left, Right, Home, End | move in the line |
| Backspace, Delete | delete the letter before or under the cursor |
| Up, Down | the last 10 commands |
| Tab | completes commands, programs, files and folders; shows the choices when there are several |
| PageUp, PageDown | scroll through the last 1000 lines |
| Ctrl+C | ends the running program |
| Alt+Shift | switches between English and Bulgarian letters |
| Volume keys | louder, quieter, mute |

Three things to know:

- **Background:** add `&` to keep the shell free, as in `httpd.aob &`. `ps` lists what runs and `kill <pid>` ends it.
- **Pipes:** `ls /bin | sort` sends the output of one command into a program. One `|` per line. The left side can be a program
  or a command that only prints (`cat`, `ls`, `echo`, `ps`, `tree`, `help`, ...). The right side must be a program.
- **Names with spaces** go in double quotes when you start a program: `notepad "my file.txt"`.

### Bulgarian letters

Switch with Alt+Shift, `keyb bg` and `keyb en`, or the button on the desktop's bar. The layout is the traditional phonetic
one: `q` is я, `w` в, `y` ъ, `v` ж, `x` ь, `` ` `` ч, `[` ш, `]` щ and `\` ю. Commands are always typed with English letters.

### The text editor

`edit notes.txt` opens a file of up to 256 KB. Ctrl+S saves and Esc saves and leaves. The arrows, Home, End, PageUp and
PageDown move the cursor.

## Folders

| Folder | What is in it |
|--------|---------------|
| `/user` | your files. The shell starts here, and `cd` alone comes back |
| `/home/<name>` | the files of each user, if there are users |
| `/bin` | programs. You can copy your own here |
| `/etc` | settings |
| `/tmp` | files in memory, gone after a restart |
| `/usb`, `/usb2`, `/usb3` | USB sticks, while they are plugged in |
| `/dev` | `null`, `zero` and `random` |
| `/proc` | what the system is doing: `processes`, `cpus`, `net/arp`, `net/dev`, `net/udp` |
| `/boot` | only when AO OS is on ext4: the UEFI loader |

The system folders, and the programs that come with AO OS, cannot be deleted, moved or overwritten. A new version of AO OS
renews its programs in `/bin` and never touches the files in `/user`.

## Programs

Type a name to run a program: `snake` or `snake.aob`. AO OS looks in the current folder first and then in `/bin`.

These work in the terminal:

| Program | Use |
|---------|-----|
| `fm` | file manager. Arrows and Enter to open, Backspace for the folder above, D to delete, Q to quit |
| `more <file>` | shows a file page by page: Space, Enter for a line, Q to quit |
| `find <text>` | files and folders below this one whose name contains the text |
| `grep <text> [file]` | the lines that contain the text |
| `sort [-r] [file]` | the lines in order, or backwards |
| `tail [-N] [file]` | the last N lines (10) |
| `play <file.wav> ...` | plays sound files, 8 to 32 bits |
| `service` | see [Services](#services) |

`grep`, `sort`, `tail`, `head` and `wc` read from a pipe when no file is given.

These have a window on the desktop, and use the whole screen without it: `browser`, `files`, `notepad`, `paint`, `sheet`,
`calculator`, `clock`, `planner`, `todo`, `weather`, `tasks`, `settings`, `snake`, `mines` and `blocks`. Ctrl+Q closes
them. Their keys are in [AODE_APPS.md](AODE_APPS.md#programs).

## The desktop

![The desktop of AO OS](images/desktop.png)

- `aode` starts it. "Exit to shell" in the start menu, or `aode exit`, goes back to the same shell.
- `aode boot on` starts it at every boot. Press Esc within the first second to stay in the shell that time.
- A double click on an icon starts a program. The start menu also opens with the Windows key or Ctrl+Esc, and finds
  programs and files as you type.
- Drag a window to the left or right edge for half the screen, or to the top for all of it.
- Alt+Tab changes windows, Alt+F4 closes one, Win+D shows the desktop, and Print Screen saves a picture in `/user`.
- "New terminal" opens another shell with its own folder and history.
- Copy and paste with Ctrl+C, Ctrl+X and Ctrl+V. In a terminal, Ctrl+C copies while text is selected and otherwise ends the
  program.

Everything else is in [AODE_APPS.md](AODE_APPS.md).

## USB sticks

A stick with FAT12, FAT16, FAT32 or ext4 appears at `/usb` when you plug it in. ext2 and ext3 can only be read. exFAT and
NTFS do not work. `lsusb` lists what is connected.

Wait until a copy has finished before you pull a FAT stick out: a write that is cut off can damage its files. ext4
survives that.

## Services

A service is a program that runs in the background from the start. Create `/etc/services.cfg` with a name and a command on
each line, and restart:

```
# what runs from the start
web /user/httpd.aob
```

| Command | What it does |
|---------|--------------|
| `service` | shows all services and their state |
| `service stop web` | stops one; also `start` and `restart` |

- A service that fails starts again after a second. After five failures in a row, each within ten seconds, it stays off.
- What it prints is in `/tmp/web.log` until the next restart. It gets no keys.
- There can be 16. Changes to the file count from the next restart.

## Users and permissions

Users need AO OS on ext4. At first there are none, and everyone may do everything. `user add ana` creates the first one and
asks for two passwords: one for `root` and one for `ana`. From then on the computer asks who is there when it starts.

| Command | What it does |
|---------|--------------|
| `user`, `user add <name>`, `user del <name>` | list, add and remove users |
| `passwd [name]` | change a password |
| `whoami`, `logout` | who is logged in; let somebody else log in |
| `stat <name>` | the owner and the mode of a file |
| `chmod 640 <name>` | who may use a file |
| `chown <user> <name>` | give a file to somebody else (root only) |

A mode has three digits: the owner, the owner's group, and everyone else. Each is the sum of 4 (read), 2 (write) and 1
(enter a folder). Only root can install, mount, add users, and change the network and the firewall. The disk is not
encrypted. How it works: [EXT4.md](EXT4.md#users-owners-and-permissions).

## Settings files

All are plain text and can be changed with `edit`.

| File | What it sets | Change it with |
|------|--------------|----------------|
| `/etc/aode.cfg` | the desktop: `boot=1`, `color=2458E8`, `dark=0` | `settings`, `aode boot on` |
| `/etc/network.cfg` | addresses and DNS, see [NETWORK.md](NETWORK.md#settings) | `netconf` |
| `/etc/firewall.cfg` | what may come in and go out, see [NETWORK.md](NETWORK.md#firewall) | `firewall` |
| `/etc/services.cfg` | what runs from the start | `edit` |
