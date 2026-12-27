# Changelog

All notable changes to AO OS will be documented in this file.

## Unreleased - A graphical boot menu

- The boot menu is on the desktop's wallpaper, for the mouse and the keyboard, USB keyboards included: command line, desktop, install, and the screen's resolution. UEFI has it too, without the resolution.
- It starts by itself after five seconds, unless a key is pressed. It replaces "Press Esc for the shell".
- The chosen resolution is kept for the next starts, in the boot loader's first sector on the disk. Keys 1 to 5 while the computer starts choose one for that start.
- With users, the installer in the menu asks who it is first.
- The terminal's status bar stays away while a program in front draws over it: the menu, and every other program on the whole screen.
- The menu is a part of the desktop's program (`core/bootmenu.c`), started by `kernel/window/bootmenu.c`. The text menu in stage 2 is gone.

## Unreleased - The installer has a window

- `install` opens a graphical installer, by mouse and keyboard: the disk, the file system, a last check, how far it is, and what went wrong if it fails. It has the whole screen in the shell and a window on the desktop, where it can run now. The boot menu opens it too.
- It shows which file systems fit a disk, and recommends one. Nothing is erased before a box is marked for it.
- After an installation the computer restarts when told to, or after half a minute, so that there is time to take the stick out.
- `install text` asks in the terminal as before; so does `install` where there is no graphics mode.
- The installer is a program, `/bin/install.aob` (`apps/window/install.c`). The kernel does the work: `SYS_INSTALL` (87), in `include/ao/install.h`, for root and for a program with the new right `AO_DISK`.

## Unreleased - The desktop is a program

- AODE runs in user mode, as `/bin/aode.aob` (`apps/desktop/aode/`). The kernel keeps only the windows' pixels, the keys that wait for programs, and the terminals (`kernel/window/`).
- When the desktop crashes, it starts again by itself: programs keep their windows and what is not saved yet. If it crashes within 10 seconds of its start, the terminal comes back.
- For the desktop alone: `SYS_DESKTOP` (86), in `include/ao/desktop.h`.
- Text in the terminals of the desktop takes less work: only what is seen is drawn.
- Tests: what happens to the windows when the desktop is killed, in `make test-qemu-aode`.

## Unreleased - Documentation

- A short README, and detailed documents behind it: user guide, commands, installing, network, writing programs and architecture, with an index in `documentation/README.md`.
- `BUILD.md` and `FEATURES.md` are written anew: Linux and WSL need no cross-compiler, and all limits are in one place. The finished work plan `AODE_NEXT.md` is gone.
- New example `hello.c`, the first program of the guide.

## Unreleased - A kernel for more

- The kernel runs on all processors at once. Memory, processes, pipes, files, disks and the network have locks of their own instead of one for everything, and each processor has a queue of threads and takes from the others when it has nothing to do. Programs that read the same files, use pipes or ask for memory get more done with more processors now, not only those that compute; what one network card carries stays the same. Several TLS handshakes run at the same time.
- What was read from files lately stays in memory (up to 8 MB) for all programs, until a file is changed.
- 256 processes and threads instead of 32, 256 open files, 128 pipes and 16 windows on the desktop. A kernel stack takes memory only while it is used.
- All of the memory is used, not only the first 2 GB.
- SMAP: the kernel can touch a program's memory only where it means to; all system calls copy what they get and give.
- NVMe, SATA and IDE disks interrupt when they are done, and who waits for them sleeps. Before, a slow disk moved at most 6 MB a second while others worked.
- A driver for SATA disks (AHCI). AO OS starts from them, and `install` offers them.
- Text is UTF-8 everywhere instead of Windows-1251: names of files with up to 255 bytes, commands, system calls and what programs save. Old files in Windows-1251 still open, and are saved as they were. For programs: `SYS_READNAMES`, and `utf8.h` in `ao.h`.
- 64 TCP and 16 TLS connections at once instead of 16 and 4. TLS sessions are resumed with tickets.
- A TLS server that does not answer does not hold up the handshakes of others any more.
- TCP does not start slowly again for each piece that a program sends.
- Fixed: a TCP connection ended when the network card was busy for a moment. The data is sent again now.
- Fixed: the first processor was not told to forget pages that others had given back.
- Tests: `make test-quick` for while one works, a stress test and TLS sessions in QEMU, disks that interrupt, and `make test-qemu-big` with 1 to 8 GB. The tests in QEMU type faster and do not wait for this computer's disk: a start takes 3 s instead of 7, and the parts of the network test run at the same time.

## Unreleased - Hardware

- `shutdown` switches real computers off, not only QEMU: it uses the registers and values from the firmware's tables (ACPI). `reboot` does what they say first, too.
- Sound: a driver for Intel HD Audio. Programs play with `ao_sound`, several at once; `volume` sets how loud it is, and headphones silence the speakers. Beeps come from there too, as new computers have no PC speaker.
- New program `play` for `.wav` files of any rate, 8 to 32 bits.
- The keyboard's keys for the volume work, and the desktop's sound sign shows it; a click on the sign opens a line that sets it. Files and the menu's search open `.wav` files.
- `make run` and `make run-disk` start QEMU with sound.
- `lspci` lists the devices on PCI and which driver has each. The drivers for USB, NVMe, eMMC and network cards get their devices in one place now (`kernel/drivers/pci/driver.c`); a device that its driver gives up cannot reach the memory any more.
- Tests: how to switch off in `make test-kernel`, and `make test-qemu-hardware`.

## Unreleased - Damaged network input

- Fixed: a server could crash the kernel with one TCP segment that acknowledges a byte 2^31 away from what was sent.
- Fixed: when sending on a TCP connection had been given up, a program that sent again made the kernel read outside of the program's data. The connection is over then.
- Fixed: the last acknowledgement arriving at the wrong moment could make one byte too many leave.
- Fixed: a packet with a forged sender could make the computer answer to everyone in the network, and TCP requests to everyone were taken.
- Fixed: over IPv6, answers went to senders without an address.
- Fixed: a firewall rule for all of IPv4, written `::ffff:0:0/0`, was saved in a form that could not be read again, so that nothing came in after the next start. `0.0.0.0/0` is understood now.
- Tests: `make test-net` and `make test-tls` give the network, the firewall's rules, the settings and the answers of servers random damage.

## Unreleased - Network settings

- `netconf` can set a fixed IPv4 address with a gateway, the DNS server, and whether there is IPv6. The settings are in `/etc/network.cfg`; without that file all is as before.
- The network starts after the file system, so that it can read them, and after the firewall's rules. With a fixed address nothing waits for DHCP.
- The desktop says that the network is connected for a fixed address too.
- Fixed: with the NE2000 card many connections that were answered at once could stall for a minute and more. The driver uses all of the card's memory now, if it has 32 KB.
- Tests: the settings in `make test-net`, and a new part `config` in `make test-qemu-net`.

## Unreleased - Firewall

- `firewall` shows and changes rules for what may come in and go out, by protocol, port and address, for IPv4 and IPv6. Answers to what the computer itself started always come in. The rules are in `/etc/firewall.cfg`; if that file is wrong, nothing comes in. Without rules all is as before.
- Fixed: over IPv6 the first answer to a neighbour that had been silent for a minute was lost.
- Tests: the rules in `make test-net`, and a new part `firewall` in `make test-qemu-net`.

## Unreleased - Sockets

- Programs can use many connections at once: `ao_poll` waits until one of up to 64 sockets has something to do, `ao_nonblocking` makes the calls on a socket return at once, `ao_connect_start` connects without waiting, and `ao_sock_option` sets how long receiving and sending may take. The README has a table of what they are called elsewhere.
- `httpd` serves up to 8 visitors at once; before, a slow one held up all the others.
- Closing a connection does not wait for the other side any more, neither does the end of a program: the kernel sends what is left and says goodbye by itself.
- 16 TCP connections at once instead of 8, and 8 instead of 4 that wait to be accepted.
- Receiving returns early when a signal comes, like `ao_accept`.
- Tests: what goes on without a waiting program in `make test-net`, and a new part `sockets` in `make test-qemu-net`.

## Unreleased - IPv6

- The computer takes IPv6 addresses by itself, from what the router announces, next to the IPv4 one from DHCP. `netconf` shows them. They are random, not made from the number of the network card, and new at each start.
- `ping`, `wget`, `nslookup`, `tcp-connect`, `udp-send`, the browser, and servers such as `httpd` work over IPv6. An address in a web address stands in brackets: `http://[fe80::1]/`.
- A name with addresses of both kinds: IPv6 goes first if the computer has a global address; if one does not answer within 3 s, the other is tried.
- For programs: `ao_connect_host` (a name or an address of either kind), `ao_lookup`, `ao_send_to` and `ao_recv_from`. The older calls still work, with IPv4.
- Certificates for an IPv6 address are accepted for it.
- Fixed: a download could pause for 5 s again and again if the other side sent larger segments than we do.
- Tests: IPv6 in `make test-net`, and `make test-qemu-net`.

## Unreleased - Faster disks

- Up to 64 KB go to or from a disk in one command, on ATA, USB, eMMC and NVMe, instead of 512 bytes. Reading and writing large files and `install` are several times faster.
- Other programs run while a disk works; before, everything stood still until each command had ended.
- The controller of an eMMC copies the data itself (DMA), if it can.
- `cp` copies files of more than 64 KB in pieces of 64 KB; smaller ones are there whole or not at all (that was 16 KB).
- Tests: `make test-qemu-disk`.

## Unreleased - ext4

- Sticks and disks on USB with ext4 show up at `/usb`, `/usb2` and `/usb3` like those with FAT, to read and to write. ext2 and ext3 are for reading only.
- Every change goes through the journal: after a power cut, or when the stick is pulled out, a file has its old contents or its new ones. What Linux left unfinished in the journal is finished too.
- `install` can put AO OS on ext4 (choice 4), with a small FAT volume in front of it, at `/boot`, for UEFI.
- Users, if AO OS is on ext4: `user add` makes the first, and from then on everyone logs in. Files have an owner and a mode (`stat`, `chmod`, `chown`); also `passwd`, `logout`, `whoami` and `user del`. Without users all is as before.
- `todo`, `planner`, `weather` and Print Screen keep their files in the folder of who uses them; `ao_chdir("")` goes there.
- On a disk with several partitions the first one with FAT or ext4 is used, and the firmware's own only if there is no other.
- What is written to a disk on USB is flushed out of the disk's own cache.
- Tests: `make test-ext4`, and a new part `linux` in `make test-qemu-usb`, and `ext4`, `ext4_disk` and `users` in `make test-qemu-uefi`.

## Unreleased - GPT

- `install` puts AO OS into a partition of a GPT on the eMMC or NVMe drive, so that firmware which wants a table finds it; it starts on a BIOS and on UEFI.
- It can also use the free space of such a drive and leave the other partitions as they are (UEFI only).
- Sticks and disks on USB with a GPT.
- `install` says that a disk does not fit the chosen file system before it writes anything.
- Tests: the GPT in `make test-fat`, a new part `beside` in `make test-qemu-uefi`.

## Unreleased - NVMe

- NVMe drives. AO OS leaves one alone unless it was started from it; `install` offers it next to the disk AO OS runs from.
- Tests: two new parts of `make test-qemu-uefi`, `nvme` and `bad_drives`.

## Unreleased - A new desktop and more programs

By Georgi Dobrev, brought onto today's kernel:

- A new look: wallpaper, drawn icons, a dark bar, smooth letters in the terminal, and dark windows (`dark=1` in `/etc/aode.cfg`, or in settings).
- The start menu is also a search for programs, files, addresses and words; the Windows key opens it. A menu for the right button, a calendar, signs for network and battery.
- Windows fill the screen or half of it. Win+D shows the desktop, Win+L only the clock, Print Screen saves a picture.
- New programs: `calculator`, `clock`, `tasks`, `todo`, `planner`, `sheet`, `weather`, `mines`, `blocks`. `paint` fills, undoes, opens and saves `.bmp`; `files` renames, copies, moves and deletes whole folders; notepad has undo and find; the browser has a start page and looks for words.
- `ao_rename`, `ao_disk`, `ao_processes`, `ao_end_process`, `ao_time`, `ao_beep` and `ao_dark` for programs. Renaming needs the right `AO_WRITE`, ending another program `AO_START`, and the system's files keep their names.
- Files in RAM may have 4 MB instead of 256 KB. The kernel may have 1000 KB, and holds its programs without their runs of zeros.
- `tools/make-disk.py` makes a disk with AO OS installed for QEMU.
- Tests: `make test-apps`, and eleven new parts of `make test-qemu-aode`.

## Unreleased - Services and shared memory

- `service`: programs that run in the background from the start of the system. `/etc/services.cfg` has a line for each, a name and its command; `service` shows them, `service start|stop|restart NAME` controls them. One that fails starts again after a second, but not after five failures in a row. What a service prints is in `/tmp/NAME.log`.
- `ao_shared(name, size)`: memory that several programs see, also ones that did not start each other. Locks and `ao_wait` work in it. It needs the right `AO_START`.
- Tests: in `make test-qemu-process`.

## Unreleased - Threads, pipes and a C library

- Threads: `ao_thread_start`, `ao_thread_join`, up to eight besides the first one, at the same time on several processors; `ao_lock`/`ao_unlock`, conditions, and `ao_wait`/`ao_wake` to sleep on a number in memory. A program ends with all of its threads.
- `ao_pipe` gives a program a pipe, and `ao_spawn_with` says what a child has as its input, output and errors: a pipe, a file, the terminal or nothing. A child started with `ao_spawn` has those of its parent, so in a shell pipeline it now writes into the pipe too.
- Files, pipes and the terminal are all handles, 16 for each program; `ao_read` and `ao_fwrite` work on any. 0, 1 and 2 are input, output and errors, so `ao_open` now starts at 3.
- A small C library for programs (`lib/`): `main(argc, argv)`, `printf`, `malloc`, strings. Only what a program uses gets into it; `_start` and `ao.h` alone still work.
- Up to 32 processes and threads instead of 16. Pages taken away from a program are forgotten by all processors before they are used again.
- Names given to system calls are copied before they are checked, so another thread cannot change them in between.
- The largest source files are divided: `include/ao/`, `include/aoui/`, `kernel/fs/vfs/`, `kernel/memory/vmm/`, `kernel/crypto/ecc/`, `apps/window/notepad/`, `bootloader/stage2/menu/`, `tools/mkfs/`, `tools/tests/aode/`.
- Tests: `make test-qemu-process`.

## Unreleased - Programs

- AOB version 3: programs run at any address, another one at each start, and may have 64 MB. Those of versions 1 and 2 still work.
- `AO_NEEDS(...)`: a program says whether it needs to read files, change them, start programs or use the network, and may do nothing else. All programs in `apps/` say so; the browser cannot open files.
- The header of a program is checked in one place, and damaged files are refused with a reason.
- A program that is ended for a mistake shows where in the program it was (`program+0x...`).
- The format is described in `AOB.md`.
- Keys typed while the disk is busy are no longer lost, and a mouse interrupt no longer takes a key.
- Tests: `make test-kernel` and `make test-qemu-memory`.

## Unreleased - Memory

- A program gets a page of memory when it first touches it, not when it asks. The limit of 4 MB for each program is gone: a heap may have 1 GB, if the computer has it. The stack may have 1 MB instead of 16 KB. 1 MB always stays free for the kernel; a program that finds nothing left is ended with "Out of memory".
- The stack, the heap and the mappings are at other addresses each time a program starts. The code too, since AOB version 3.
- `ao_mmap(file, size)` and `ao_munmap`: up to eight pieces of memory apart from the heap, empty or with what is in a file, which is read only where it is touched.
- Running over an end of the stack or the heap ends the program at once.
- The kernel's code cannot be changed and its data cannot be run, also by the kernel itself; with SMEP it cannot run a program's memory. A page is missing below each kernel stack.
- `ao_sbrk` has a new number (58, before 39), because it returns a whole address. Programs that use the heap must be compiled again; older ones are told that there is no memory.
- Tests: `make test-qemu-memory`.

## Unreleased - Several processors

- AO OS uses up to 16 processors. Programs run on them at the same time; the kernel runs on one at a time. In QEMU, four programs that compute are done about three times sooner with four processors.
- Programs that wait for a pipe, a child or the filesystem sleep until it is ready, instead of looking at every tick.
- `sysinfo` and `neofetch` say how many processors there are; `/proc/cpus` shows how busy each one is.
- Tests: `make test-qemu-smp`; the other QEMU tests run with two processors (`AO_SMP=4` for another number).

## Unreleased - Browser

- `browser.aob [address]`, also as an icon on the desktop: web pages as text with links, over HTTPS and HTTP. Redirects, UTF-8 and Windows-1251, links to a place in a page, and the way back.
- Pages are read in the program, without the kernel's rights. No pictures, scripts or styles.
- Cookies, so that one can log in. They are kept in memory until the browser is closed, at most 64 and 20 for each site. Cookies for HTTPS do not go over HTTP, and a form on another site is sent without those of who has logged in (`SameSite`).
- Forms: text and password fields, text areas, checkboxes, choices, lists and buttons, sent with GET or POST. The browser asks before it sends one again, or from an HTTPS page without encryption.
- The kernel's HTTP parsers (`http_parse.h`) can be compiled into programs; header lines may have 5119 characters.
- `aoui.h`: a text field and a scroll bar's thumb of their own (`ui_field_key`, `ui_draw_field`, `ui_draw_thumb`).
- The programs are in `apps/terminal/` and `apps/window/`; the folder says how one runs, and a program may be a folder of its own. `aoui.h` can be included by several files of a program.
- Tests: `make test-browser`, and the part `browser` of `make test-qemu-aode`.

## Unreleased - IOMMU

- On computers with Intel VT-d, devices reach only the memory their driver gives them, and those without a driver none. `sysinfo` says whether it is on and which device was stopped last.
- Tests: `make test-qemu-iommu`.

## Unreleased - UEFI and laptops

- AO OS starts on computers with UEFI. `make usb` builds `ao-os-usb.img`, for a stick that starts on both kinds; the screen has the resolution the firmware chose.
- eMMC storage. AO OS leaves it alone unless it was started from it; `install` offers it next to the disk AO OS runs from.
- A clock for computers whose PIT does not tick: the processor's own timer.
- FAT32 has larger clusters on disks over 512 MB; its tables would have taken about 1 GB of a 64 GB one.
- `install` keeps the UEFI loader that is on the disk.
- Made for the Geo GeoBook 2e, not tried on a real one yet. Its touchpad and Wi-Fi have no drivers. Tests: `make test-qemu-uefi`.

## Unreleased - System folders

- The disk has folders with a purpose: `/bin` for programs, `/etc` for settings, `/dev` for devices, `/proc` for what is running, `/tmp` for files until the restart, `/usb` for sticks and `/user` for your files. Shells and the desktop's programs start in `/user`.
- Programs run by name from any folder: `paint` instead of `/paint.aob`. The current folder comes first, then `/bin`. Tab, `which` and pipes know them too.
- AO OS makes the folders on any FAT disk that it uses as its own, also one that was empty, and renews the programs when they are another version's.
- The system's folders and programs cannot be deleted, moved or written over.
- `ls` takes a folder, `cd` alone goes to `/user`, and `cd /dev` and `cd /proc/net` work. New: `/dev/random`.
- Short names keep their small letters, as on Windows; they were always shown in capitals.
- `aode.cfg` moved to `/etc/aode.cfg`. On a disk from before, programs and files in `/` stay there and can be deleted or moved by hand.

## Unreleased - USB

- USB keyboards, mice and hubs work, also when plugged in later. `lsusb` lists the devices.
- USB sticks and disks with FAT12, FAT16 or FAT32 show up at `/usb`, `/usb2` and `/usb3` when plugged in, and leave when pulled out. A shell that was in one says that its folder is gone.
- AO OS can start from a USB stick and keep its files on it. `install` writes to the disk AO OS started from, and says which before it asks to erase it; before, it always took the first ATA disk, even one with something else on it.
- `cd` works into every mounted filesystem with folders, and `..` leads out again.
- `reboot` has a second way for computers without a keyboard controller.
- Finding room for a file no longer starts at the beginning of the disk each time.
- Only xHCI controllers; see the limitations in the README. Tests: `make test-qemu-usb`.

## Unreleased - Home, End, Delete

- Home, End and Delete work on the command line, in `edit`, in notepad (with Shift, Home and End select) and in the text fields of windows, which now have a cursor. For programs: `AO_KEY_HOME`, `AO_KEY_END`, `AO_KEY_DELETE`.
- `edit` has a cursor that goes anywhere: the arrows, Home, End, PageUp and PageDown. Before, text could only be added and taken away at the end, and a file of over 1000 lines lost its first ones on the screen.

## Unreleased - Several terminals

- "New terminal" in the desktop's start menu opens another terminal, with its own shell, history, folder and running program. Its close button ends the program there and then the shell; a second click makes a program end that does not want to.
- A text program started from the menu goes to a terminal that waits for a command, or to a new one. Before, it did not start while the terminal was busy.
- Every process has its own current directory, the shells too. A command is not run when its folder was removed meanwhile.
- `edit` can be open several times; its memory is taken only while it runs.

## Unreleased - Cyrillic, and the GNU GPL

- The license is the GNU General Public License, version 3. It was MIT; that notice is in `LICENSE-MIT.txt` for the code from that time.
- Bulgarian letters on the screen in every graphics mode, in the shell, the editor and all programs. Text has one byte per character, in code page Windows-1251 (`include/cp1251.h`).
- A Bulgarian phonetic keyboard: Alt+Shift, `keyb bg` / `keyb en`, or the button on the desktop's bar, which shows the one in use. Letters that are commands in a program (`q`, `n`, `y`...) work with both.
- File names can be Cyrillic on FAT disks, stored in Unicode as other systems do; case does not count.
- `cat`, `edit` and notepad read UTF-8 files; the last two save them as UTF-8 again. Large files work too.

## Unreleased - Copy and paste, a better command line

- A clipboard for all programs: up to 256 KB of text (`ao_clip_set`, `ao_clip_get`, system calls 56 and 57). It stays when the program that copied ends.
- Notepad selects with the mouse, Shift with the arrows and Ctrl+A; Ctrl+C copies, Ctrl+X cuts, Ctrl+V pastes. Text fields of windows take Ctrl+V.
- The desktop's terminal: a drag selects, Ctrl+C copies while something is selected (and stops the program otherwise), Ctrl+V pastes. At the prompt only the first line is pasted and it waits for Enter, so pasted text never runs by itself; the editor gets all of it.
- The command line: Left and Right move in it, Tab completes commands, programs, files and folders, and shows what fits when there are several. Lines longer than the screen can be edited.
- `AO_KEY_SHIFT` is added to the arrow and page keys while Shift is down, in windows. Shift codes that keyboards send around the arrows no longer count as Shift.
- Without the desktop, Ctrl+C no longer ends a program made with `aoui.h`, which lost unsaved text in notepad; Ctrl+Q closes it.

## Unreleased - AODE, part 2: safer, sorted and polished

- `install` does not run inside the desktop, where it froze the system. Esc in the first second keeps the desktop from starting at boot.
- `reboot` and `shutdown` ask open programs to close first. A save that does not fit keeps the old file (`ao_write_file`, system call 54).
- A kernel stack that overflows stops the system with a message. One program can hold 8 of the 32 file handles.
- The start menu shows the programs that can be used from it, the terminal, "Restart" and "Shut down", and works with Ctrl+Esc and the arrows.
- The bar says why a program did not start. Notepad's title has the file's name (`ao_window_title`, 55). A window cannot be moved out of reach.
- `ao_spawn` and a program's arguments take double quotes around words with spaces; `files` opens files in such folders.
- The shell no longer prints "Process created" before a program; the line goes to the serial log.
- A slow disk is no longer taken for a broken one: the driver waits up to ten seconds of real time, where it gave up after about a fifth of a second in QEMU and a save failed.
- `strncpy` in the kernel wrote one byte past its limit when the text was shorter.
- `kernel/aode/` has a folder for each job. The host tests run with memory checkers in CI, and a compiler warning fails it.

## Unreleased - AODE, the optional desktop

- `aode` starts a desktop with windows, icons, a taskbar and the shell in a terminal window; `aode exit` or "Exit to shell" leaves it. AO OS still starts in the shell: `aode boot on`, the settings program or the installer's question make the desktop start at boot (`/aode.cfg`).
- New programs: `files.aob`, `notepad.aob` and `settings.aob`. They also work without the desktop, on the whole screen.
- For programs: `ao_window`, `ao_window_size`, `ao_rmdir`, `AO_KEY_PAGEUP/PAGEDOWN` (system calls 51-53), and the toolkit `include/aoui.h`. A program that draws without asking for a window gets one of 640x480. `aobcompile -w` marks a program that opens a window.
- Every file call takes paths of several names (`/apps/x.aob`), from any folder.
- A waiting process gives up the processor at once instead of holding it until the next tick.
- Alt+Tab and Alt+F4 reach programs as keys; the right Ctrl key no longer swallows the next key.
- Tests: `make test-kernel`, `make test-aode`, `make test-qemu-aode`. See `AODE.md` and `AODE_APPS.md`.

## Unreleased - Pipes from commands, text-screen programs, mouse wheel

- A pipe can start with a command that only prints (`cat`, `ls`, `echo`, `ps`, `tree`, ...): `cat notes.txt | grep.aob x`. Error messages (red) stay on the screen. The output is collected whole, up to 64 KiB, and there is still only one `|` per line.
- Programs can use the text screen: `ao_term_size()` and `ao_put_cell()`, plus `AO_KEY_UP/DOWN/LEFT/RIGHT`.
- New programs: `fm.aob` (file manager: open, view, delete, keyboard or mouse), `head.aob`, `tail.aob`, `wc.aob`, `find.aob`. `more.aob` uses the screen's real height.
- The mouse wheel works (`AO_MOUSE_WHEEL`), and the mouse reports 200 times a second.
- `wget <url> <file>` saves up to 1 MiB (was 16 KiB; a ramfs file still ends at 256 KiB).
- CI: newer actions (Node 24) and a 10 minute limit per job.

## Unreleased - Programs that come with AO OS

- `apps/` holds the programs every system gets: `grep.aob` (lines containing a text, from a file or standard input), `sort.aob` (`-r` for backwards), `more.aob` (a file a page at a time), `snake.aob` (graphics mode, W A S D) and `paint.aob` (moved here from `examples/`). The Makefile builds them into `.aob` files and `tools/mkapps` turns those into `build/apps_data.c`, so they travel inside the kernel.
- The installer copies them to the new volume with the kernel's FAT driver (FAT12, FAT16 and FAT32 checked: they are on the disk after the reboot and `fsck-ao` finds it clean). A live system (no FAT disk) has them in its ramfs.
- `grep.aob` and `sort.aob` read standard input too, but a pipe only connects two `.aob` programs, so `cat file | grep.aob x` is not possible (cat is a shell command).

## AOB only, mouse and drawing for programs

- AOB is the only executable format. The ELF loader, `.elf` in the shell and in pipes, and `elf.h` are gone; `ao_spawn` starts `.aob` files. `tools/aobcompile` (now built by `make host-tools`) turns what the C compiler links for 0x200000 into an `.aob` (version 2: a read-only executable part and a non-executable writable part, plus bss). A program may be up to 6 MiB (was 16 KiB); the loader reads it in pieces. Version 1 files still load.
- `examples/Makefile` builds every example (`httpd`, `fetch`, `udpecho` too) into `.aob`; the tests in `tools/tests/user` are `.aob` as well.
- PS/2 mouse (IRQ12, `kernel/drivers/input/mouse.c`) with an arrow pointer drawn over everything by `gfx.c`.
- Mouse events: the driver queues what the mouse does (moved, pressed, released, with the pixel and the text cell under the pointer) and `ao_mouse_event` hands them out one at a time, so a program no longer has to poll the position. Moves still waiting are folded into one; only the program that has the keyboard receives them. `examples/paint.c` uses them; `tools/tests/user/mouse.c` prints them.
- System calls 42-48 (48 is `ao_mouse_event`): `ao_getkey` (a key without waiting), `ao_screen`, `ao_fill_rect`/`ao_draw_pixel`, `ao_draw_text`, `ao_blit`, `ao_mouse`. The terminal is redrawn when a program that drew ends. `examples/paint.c` paints with the mouse.

## Graphics layer, status bar and resolutions

- `include/gfx.h` (`kernel/drivers/display/gfx.c`) draws on the framebuffer: `gfx_fill_rect`, `gfx_draw_char`, `gfx_draw_string` in pixels with the BIOS 8x16 font. The terminal (`fb.c`) is built on it, so a window system can be too.
- The last row of the screen is a status bar (uptime and free RAM, redrawn once a second from the timer); the terminal and `edit` use the rows above it.
- The boot menu has a resolution line: keys 1-5 pick 1920x1080, 1280x1024, 1024x768 (default), 800x600 or 640x480, and the bootloader falls back to the next smaller one the BIOS has. The terminal holds up to 240x70 cells. Checked in QEMU at 1920x1080, 1280x1024 and 1024x768.

## VESA graphics

- The bootloader asks the BIOS for a 32-bit linear-framebuffer mode (1024x768, else 800x600, else 640x480) and keeps the BIOS 8x16 font; with no such mode it stays in 80x25 text mode. Stage 2 grew to 6 sectors, so the kernel now starts at sector 7 (`include/bootlayout.h`). The framebuffer, which sits above 2 GiB, is mapped uncached.
- The framebuffer is mapped write-combining when the CPU has a PAT (uncached otherwise), so drawing is a burst of stores. 800x600 and 640x480 were checked in QEMU as well as 1024x768.
- The terminal draws with the font into the framebuffer (128x48 cells at 1024x768, a cell is redrawn only when it changed, the cursor is an inverted cell). `terminal_cols()`, `terminal_rows()` and `terminal_put_cell()` replace the editor's direct writes to 0xB8000.
- `tools/tests/qemu_files.py` reads the screen from the terminal history in kernel memory (symbols from `nm`), because there is no text buffer at 0xB8000 any more.

## Files and heap for programs

- Files of any size: `ao_open` no longer copies the whole file (it was capped at 16 KiB with 8 handles); reads go to the disk on demand. 16 handles.
- System calls 34-41: `ao_fwrite` (with `ao_open_mode`, `AO_O_WRITE`, `AO_O_APPEND`), `ao_seek` (from the start, here or the end), `ao_readdir`, `ao_mkdir`, `ao_unlink`, `ao_sbrk`, `ao_chdir`, `ao_getcwd`. A write replaces or adds bytes at the position; it cannot start past the end of the file.
- `ao_readdir_n` lists up to 64 entries per call. A call in a directory that has been removed fails instead of landing in a parent. `hexdump` draws a part of a line at a time (100 KB in 12 s, was over 40 s). `install`, `mount` and `umount` wait for programs using the filesystem.
- Each program has its own current directory (it starts as its parent's); the shell's does not move. `chdir` takes one name, `..` or `/` at a time, like `cd`.
- The filesystem lets one caller in at a time (`fs_lock`), so two programs writing at once no longer corrupt each other or the shell. `tools/tests/user/files.c` runs two appenders; `make test-qemu` runs it under QEMU.
- Heap: `ao_sbrk` grows a heap of almost 4 MiB (a process has 1024 pages for code, stack and heap together) from 0x80000000, above everything the kernel maps, so it works with any RAM size (checked with 1200 and 3000 MB). The page allocator only hands out the first 2 GiB, which is all the bootloader maps. Lowering the break gives the pages back (a process can hold 4 MiB in all).
- FAT and ramfs have positional read and write (a ramfs file may be up to 256 KiB). `cat` reads a file of any size a piece at a time, and `edit` opens files up to 256 KiB (was 16 KiB). `wc`, `head` and `hexdump` read a piece at a time, so any size. `cp` and `mv` do too for a file over 16 KiB, but only to a new name (a smaller file still goes in one atomic step). `wget` and `write` still stop at 16 KiB. The pseudo filesystems are read-only and go through whole-file reads. The shell's prompt reads the directory under the same lock. Tests: `make test-fat`, `tools/tests/user/files.c`.
- ELF files with a bss-only segment load (the offset check ignored that it has no bytes in the file).

## Unreleased - Long file names

- FAT: long file names (VFAT) are read, listed, created and deleted; they used to be skipped, and longer names were silently cut to 8.3. ASCII only.

## Unreleased - Children and signals

- System calls 28-33: `ao_spawn`, `ao_signal`, `ao_kill`, `ao_getpid`, `ao_getppid` (and the return from a handler). Ctrl+C sends SIGINT to the foreground program.
- `ao_waitpid` returns the pid that ended (it returned the exit code), accepts -1 for any child, and reports 128 + signal for a killed one.
- Children of a process that ends are handed to the kernel and reaped. `ps` shows the parent.

## Unreleased - UDP and TLS for programs

- System calls 23-27: UDP sockets (`ao_udp_open`, `ao_sendto`, `ao_recvfrom`; up to 1472 bytes) and TLS connections (`ao_tls_connect`, `ao_tls_error`). Process kernel stacks are 16 KiB so that a handshake fits.
- Up to 4 TLS connections at once; handshakes take turns.
- `fetch.elf` speaks HTTPS on port 443; new example `examples/udpecho.c`.
- A server certificate whose key usage does not allow signing is refused.

## Unreleased - Sockets and TLS 1.2

- Socket system calls (16-22): resolve, connect, listen, accept, send, receive, close. A program's sockets are closed when it exits and reset when it is killed or crashes.
- TCP accepts incoming connections (up to 8 connections and 4 listening ports). Received frames are processed with interrupts off, so a killed process cannot leave the stack locked.
- Example programs: `examples/httpd.c` (web server) and `examples/fetch.c` (HTTP client), built with `make -C examples elf`.
- TLS 1.2 with ECDHE and AEAD cipher suites, beside TLS 1.3, and key exchange on P-256 and P-384.

## Unreleased - Randomness, boot area, FAT variants

- New random number generator: entropy from a jitter collector, interrupt timing, the PIT and `RDSEED`/`RDRAND`, behind a ChaCha20 generator with fast key erasure. It refuses to run without a usable source.
- The boot area holds a kernel of up to 768 KiB (was 240 KiB) and the bootloader reads exactly the kernel's size, by LBA (the old CHS reads assumed a geometry and failed past 1008 sectors). Volumes are now formatted with 2048 reserved sectors.
- FAT12, FAT16 and FAT32 each have their own file, in the driver and in the installer. The unused old FAT12 driver is gone.

## Unreleased - HTTPS

- `wget` fetches `https://` URLs and follows redirects into them. Own TLS 1.3 client (`kernel/net/tls/`) with certificate verification against built-in roots, on own primitives (`kernel/crypto/`). See the README for its limits.
- HTTP response headers are parsed line by line, so sites with very long headers work.
- `make test-tls`: published test vectors, openssl signatures and real handshakes with `openssl s_server`.

## Unreleased - virtio-net

- Driver for virtio-net (legacy PCI); it and the NE2000 sit behind `include/nic.h`.

## Unreleased - TCP sliding window

- Uploads use a sliding window with slow start, congestion avoidance and fast retransmit instead of one segment at a time. `make test-net` covers loss and small windows.

## Unreleased - Source layout

- The large source files are split into subsystem folders (shell, processes, FAT, system calls, network layers, interrupt stubs, stage 2). No behaviour change.

## Unreleased - netconf

- The `ifconfig` command is now called `netconf`.

## Unreleased - DHCP lease renewal

- The lease is renewed at T1 (unicast), rebound at T2 (broadcast) and, if it runs out or the server refuses it, dropped and requested again - all from the timer tick, without blocking. `ifconfig` shows the time left. `make test-net` covers it.

## Unreleased - waitpid limited to children

- Security: a user program can only wait for (and reap) its own children; it used to be able to reap any process by PID. The shell can still wait for anything.

## Unreleased - Crashing programs no longer halt the machine

- A CPU exception raised by ring 3 code (page fault, #GP, divide error, invalid opcode, ...) kills only that process, with exit code 128 + vector, and the shell carries on. Kernel-mode exceptions, NMI, double fault and machine check still stop the machine. `tools/tests/user/crash.c` triggers each case.

## Unreleased - Pipe hang

- Pipes: writing more than the 1 KiB buffer hung the writer forever (the compiler had turned the wait into a jump to itself), and buffer updates were not protected against preemption. A dying process now also closes its pipe ends before it can be switched out.

## Unreleased - User space hardening

- Security: syscalls reject non-canonical addresses (a user program could halt the machine with #GP), require output buffers to be writable by the caller, and interrupt entry clears the direction flag. `tools/tests/user/` has the hostile test programs.
- Security: the kernel's BSS (including process kernel stacks) overlapped the user address window starting at 0x200000, and the ELF loader accepted segments on top of the kernel itself (ring 3 code would then run in ring 0). BSS now lives at 10 MiB, is zeroed at boot, and ELF segments must start at or above 0x200000. The OS now needs at least 16 MiB of RAM.

## Unreleased - Larger RAM filesystem files

- RAM filesystem files can be up to 16 KiB (was 512 bytes); contents are allocated from the kernel heap. `make test-ramfs` covers it.
- `edit` opens files up to 16 KiB (a file over 4 KiB used to open as new and be emptied on save), and `cat` no longer puts a 16 KiB buffer on the 16 KiB boot stack.

## Unreleased - Own FAT tooling

- `tools/mkfs-ao.c`: FAT12/16/32 formatter (`-F`, `-n`, `-s`, `-r`, `-R`, `-f`, `--fsinfo`, `--backup`, `--keep-reserved`); `make host-tools` builds it with `tools/fsck-ao.c`, a read-only checker (FAT copies, chains, cross-links, lost clusters, sizes, FSInfo, backup boot sector).
- `make test-fat` no longer needs dosfstools/mtools; set `MKFS_FAT`/`FSCK_FAT` to cross-check with them. Added an fsck self-test and MinGW support (`fseeko`, packed-struct layout).
- `floppy.img` is formatted with `mkfs-ao`.
- `mkfs-ao` picks the default cluster size by volume size (FAT spec tables) instead of the smallest possible.
- Fixed: a failed `install` left the master drive selected, so later file operations on a second-drive FAT volume wrote onto the boot disk. The installer now restores the drive and drops the block cache.
- Fixed: a FAT disk on the second ATA drive was never mounted - the block cache (keyed by sector only) served the boot disk's sector 0 for it. The cache is now dropped when the FAT driver switches drives.

## Unreleased - Real internet connectivity

- Split the network stack into subsystems under `kernel/net/`: `net_util`, `ne2000`, `arp`, `ip`, `icmp`, `udp`, `dhcp`, `dns`, `tcp`, `http`, `net` (private interfaces in `include/net_internal.h`).
- DHCP client at boot (falls back to 10.0.2.15/24 if no server answers); `dhcp` and `ifconfig` commands.
- IPv4 routing through the default gateway; ARP learns only on-link senders.
- DNS resolver with cache (`nslookup`); `ping` and `tcp-connect` accept hostnames and `ping` prints RTT.
- TCP: four simultaneous connections, retransmission with backoff, MSS option, real receive window, FIN+data handling, half-close, RST replies.
- HTTP/1.1 client with chunked decoding and redirects; `wget <url> [file]`. No HTTPS/TLS.
- NE2000: MAC read from PROM, TX-busy wait, RX overflow recovery, register access made atomic against the IRQ handler.
- DNS transaction IDs/source ports, TCP ISNs/ephemeral ports and DHCP xids come from a TSC-seeded PRNG; DNS replies are accepted only from the configured resolver. `wget` reports truncated downloads.
- `make test-net`: host unit tests for checksums, DNS and HTTP parsing (incl. chunked/redirect/truncation cases).
- IDT: spurious IRQ7/IRQ15 handlers (fixes a general-protection fault under network load).
- Bootloader now loads 480 kernel sectors (was 256); FAT32 FSInfo/backup boot moved to sectors 500-502 so they no longer overlap the raw kernel.

## [Unreleased] - FAT16/FAT32 and Filesystem Hardening

### Added
- Shared FAT driver with automatic FAT12, FAT16, and FAT32 detection from BPB geometry and data-cluster count
- FAT16 and FAT32 read/write, file creation/deletion, subdirectories, and multi-cluster file support
- Per-process user address spaces with private CR3 values, private user pages, and scheduler CR3 switching
- ELF64 `ET_EXEC` loader for static executable load segments
- VFS root dispatcher with FAT and RAMFS backend operations
- VFS mount table with longest-prefix path dispatch and `/dev` ramfs mount
- Write-through sector block cache for FAT disk I/O
- Detached background `.aob`/`.elf` jobs via shell `&`, plus background process reaping
- `waitpid` process waiting with exit-status collection and `SYS_WAITPID`
- Scheduler-backed process sleep/wakeup ticks and `SYS_SLEEP`
- Private page-table hierarchy cleanup during process reap
- PCI bus scanner and network bootstrap with NE2000/virtio-net detection
- `/proc` pseudo-filesystem with `/proc/processes`
- `/dev` pseudo-filesystem with `/dev/null` and `/dev/zero`
- `mount`, `umount`, and `mounts` shell commands
- `netstat` shell command, NE2000-compatible TX path, IRQ-driven RX path, ARP cache/request/reply handling, IPv4 dispatch, and ICMP echo transmit/reply handling via `ping`
- ARP entry expiry/retry, IPv4/ICMP checksum validation, packet drop diagnostics, and ping sequence tracking
- Basic UDP receive dispatch with `udp-send` and `udp-listen` shell test tools
- `/proc/net/arp`, `/proc/net/dev`, and `/proc/net/udp` network observability files
- Installer selection for FAT12, FAT16, or FAT32 with capacity-aware layout generation
- FAT32 root cluster, FSInfo, backup boot metadata, and mirrored FAT handling
- `make test-fat` host integration suite using the production FAT driver with a file-backed ATA adapter
- Boundary images: 2 MiB FAT12, 32 MiB FAT16, and 128 MiB FAT32
- Regression coverage for files spanning more than 37 clusters, deletion/reuse, 96-entry directories, and corrupted FAT chains

### Changed
- Development disk image increased to 64 MiB so every installer filesystem choice is valid
- AOB execution now copies code, API metadata, and argv into the target process address space instead of using shared user mappings
- Shell can launch both `.aob` and `.elf` executables
- Stage 1 reserves the standard BPB/EBPB window; the installer keeps sectors 0-511 as the FAT reserved boot area
- Filesystem abstraction now routes through VFS, reports FAT12, FAT16, or FAT32, and falls back to ramfs only when no valid FAT volume is found
- Roadmap now tracks hardening work after background multitasking, VFS mount-table, and network bootstrap landed
- ATA IDENTIFY capacity is exposed to the installer, and ATA wait timeouts were increased for large FAT32 formats
- FAT32 allocation/free operations maintain primary and backup FSInfo free-space metadata

### Fixed
- Cyclic FAT chains can no longer return repeated data until the directory entry's file size is satisfied
- Reads now reject premature EOC, bad/reserved markers, and cluster references outside the data area
- Cluster-backed directories grow beyond their first cluster and reuse deleted entry slots
- FAT32 installation writes FSInfo and backup metadata in a stable LBA order

### Tested
- Clean FAT12/FAT16/FAT32 images pass `fsck.fat`; deliberately corrupted copies are rejected
- Full WSL kernel build succeeds with GCC, NASM, and GNU binutils

## [2.0.0] - Preemptive Multitasking, User Mode, Process Management

### Added
- **Preemptive Multitasking**
  - Round-robin process scheduler with 50ms time quantum (5 ticks at 100Hz PIT)
  - Full context switching: saves/restores all 15 GPRs + iretq frame (RIP, CS, RFLAGS, RSP, SS)
  - Timer-driven scheduling via IRQ0 handler in assembly
  - Process states: UNUSED, READY, RUNNING, BLOCKED, TERMINATED
  - Up to 8 concurrent processes (1 kernel + 7 user)
- **User Mode (Ring 3)**
  - User programs execute in ring 3 with kernel/user segment separation
  - GDT extended with user code (0x30, DPL=3) and user data (0x28, DPL=3) segments
  - TSS RSP0 updated on context switch for ring 3 → ring 0 transitions
  - User memory layout: code at 0x200000, stack at 0x800000 (16KB)
  - VMM propagates PTE_USER flag to parent page table entries
- **Process Management**
  - `process_create()` — create kernel or user-mode processes with dedicated kernel stacks
  - `process_exit()` — clean process termination with exit code
  - `process_wait()` — block until target process terminates
  - `process_terminate()` — kill a process by PID
  - Per-process 8KB kernel stacks (16-byte aligned)
  - `cpu_context_t` struct matching assembly push/pop order
- **Syscall Interface (int 0x80)**
  - Syscall dispatcher with System V AMD64 ABI calling convention
  - SYS_WRITE (1), SYS_EXIT (2), SYS_OPEN (3), SYS_READ (4), SYS_CLOSE (5)
  - IDT gate with DPL=3 so user-mode programs can invoke syscalls
  - File descriptor table for user-mode file I/O
- **Shell Commands**
  - `ps` — list running processes with PID, state, and name
  - `kill <pid>` — terminate a process by PID
  - `which <command>` — show whether a command is builtin or external
  - `calc <expr>` — basic integer calculator

### Changed
- Kernel version bumped to 2.0.0 (codename: Nebula)
- Boot menu version string updated to "v2.0.0 - Nebula"
- Kernel init order extended: ... → process_init → scheduler_start → shell_run
- Shell busy loop uses `hlt` instruction to reduce CPU usage
- `keyboard_wait_for_key()` uses `hlt` to avoid busy polling

### Fixed
- **IRQ0 handler EOI bug**: `mov al, 0x20` (PIC EOI) was clobbering the schedule_tick return value in RAX before it was used as the new stack pointer, causing General Protection Faults
- **ATA driver infinite hangs**: `ata_wait_bsy()` and `ata_wait_drq()` now have timeouts instead of infinite loops; prevents system hang when no disk is attached (`make run` without floppy)
- **Makefile header dependency tracking**: Added `-MMD -MP` to CFLAGS and `-include $(BUILD_DIR)/*.d` so header changes trigger recompilation
- **Makefile `run-disk` target**: Fixed broken `-cdrom` flag to correct `-drive` syntax
- **FAT12 `fat12_read_lfn` buffer overflow**: Fixed off-by-one in final copy loop (`k <= tmp_len` → `k < tmp_len`)
- **FAT12 cluster bounds checking**: Added `fat_offset + 1 >= sizeof(fat_table)` guard in `fat12_get_next_cluster` and `fat12_set_cluster_value`
- **SYS_READ integer underflow**: Added guard for `pos >= size` before computing remaining bytes
- **SYS_OPEN size validation**: Added check that read size doesn't exceed fd buffer
- **Stage2 stray backtick**: Removed stray backtick on line 750 that caused NASM warning
- Simplified `print_size`, `cmd_uptime`, `cmd_sysinfo`, `cmd_ls`, and `cmd_calc` in commands.c

## [1.6.0] - 64-bit Memory Management, E820, Enhanced CPUID

### Added
- **E820 Memory Map Detection** in bootloader assembly
  - INT 0x15 EAX=0xE820 called in real mode before entering protected mode
  - Memory map stored at 0x6000 (safe low memory, below boot sector)
  - Supports up to 128 entries, skips zero-length regions
  - Provides accurate physical RAM layout to kernel
- **Physical Page Frame Allocator (PMM)**
  - Bitmap-based allocator managing all 4KB physical pages
  - Supports up to 4 GB of RAM (1,048,576 pages, 128 KB bitmap)
  - Initialized from E820 memory map; falls back to 32 MB assumption
  - `pmm_alloc_page()` / `pmm_free_page()` for page-level allocation
  - Automatically reserves low memory (0-1MB), kernel code/data/BSS, and heap
  - Tracks total, free, and used page counts
- **Virtual Memory Manager (VMM)**
  - 4-level page table management (PML4, PDPT, PD, PT)
  - Uses bootloader's identity-mapped 2MB pages as base
  - `vmm_map_page()` maps individual 4KB virtual-to-physical pages
  - `vmm_unmap_page()` removes mappings with TLB invalidation
  - `vmm_get_physical()` walks page tables to resolve virtual addresses
  - Automatic 2MB huge page splitting when mapping 4KB pages within a huge page
  - Allocates intermediate page table pages from PMM on demand
- **Enhanced CPUID Detection**
  - Full CPU brand string (48-char, e.g. "Intel Core i7-..." or "AMD Ryzen...")
  - Feature flag detection: FPU, SSE, SSE2, SSE3, SSE4.1, SSE4.2, AVX, APIC
  - Extended features: NX bit, Long Mode
  - CPU family, model, and stepping identification
  - `cpu_detect()` called early in kernel init; `cpu_get_info()` returns full struct
- **Heap location fix**
  - Heap now placed after `_kernel_end` (linker symbol), no longer overlaps kernel code
  - `_kernel_start` and `_kernel_end` exported from linker script
  - Heap pages explicitly reserved in PMM via `pmm_mark_region_used()`

### Changed
- Kernel version bumped to 1.6.0
- `mem` command now shows physical RAM (from E820/PMM) and kernel heap separately
- `sysinfo` command shows CPU brand string and feature flags instead of just vendor
- `neofetch` shows CPU brand string and total physical RAM
- Kernel init order: CPU detect → GDT/TSS → IDT → Timer → PMM → VMM → Heap → drivers
- `cpu_detect_memory()` now returns actual physical RAM size from PMM instead of HEAP_SIZE

## [1.5.0] - CPU Exceptions, GDT/TSS, and Interrupt-Driven Keyboard

### Added
- **CPU Exception Handlers (ISR 0-21)** in assembly
  - All 22 CPU exceptions now have dedicated interrupt service routines
  - Division by Zero, Invalid Opcode, General Protection Fault, Page Fault, Double Fault, and 16 more
  - Exceptions with error codes (8, 10-14, 17, 21) handled correctly with uniform stack frame
  - Common ISR stub saves all 15 general-purpose registers + CR2 for full register dump
- **Blue Screen exception display**
  - Blue-screen-style crash handler with detailed diagnostic information
  - Full register dump (RAX-R15, CR2, RIP, CS, RSP, SS, RFLAGS)
  - Exception name and interrupt number displayed
  - Error code shown for relevant exceptions
  - Page Fault specific info: faulting address (CR2), cause (read/write, present/not-present, user/kernel)
  - Exception details also logged to serial console for debugging
- **Global Descriptor Table (GDT)** in assembly
  - Proper kernel-mode GDT with null, code (0x08), and data (0x10) segments
  - 64-bit long mode segment descriptors
  - `gdt_load` assembly function reloads CS via far return and all data segment registers
  - Replaces reliance on bootloader GDT
- **Task State Segment (TSS)**
  - TSS descriptor (selector 0x18) in GDT, filled at runtime with actual TSS address
  - RSP0 set for ring 3 to ring 0 stack switching
  - IST1 with dedicated 4KB stack for Double Fault handler (prevents triple-fault on stack overflow)
  - TSS loaded with `ltr` instruction during kernel init
- **Interrupt-driven keyboard input**
  - IRQ1 handler in assembly (`irq1_handler`) with proper register save/restore and PIC EOI
  - 256-byte ring buffer for keyboard scancodes
  - `keyboard_irq_handler()` C function processes scancodes into the buffer
  - `keyboard_getchar()` now reads from ring buffer instead of polling port 0x60
  - PIC mask updated to enable both IRQ0 (timer) and IRQ1 (keyboard)
- **ISR stub table** in assembly
  - Table of 22 function pointers to all exception ISR stubs
  - Available for C code to reference programmatically
- **IDT gate with IST support**
  - `idt_set_gate_ist()` function to assign an Interrupt Stack Table entry to specific IDT gates
  - Double Fault (ISR 8) uses IST1 for guaranteed clean stack

### Changed
- Kernel version bumped to 1.5.0
- IDT now registers all 22 CPU exception handlers (ISR 0-21), IRQ0, IRQ1, and syscall
- PIC mask changed from 0xFE to 0xFC to enable IRQ1 (keyboard)
- Kernel initialization order: GDT/TSS first, then IDT
- `interrupt.asm` rewritten with ISR macros, common stub, and modular structure

## [1.0.0] - AOB Executable Format

### Added
- **AOB (Aleksandar Ovcharov's Binary) executable format**
  - Custom binary format with 128-byte header
  - Magic number: `0x00424F41` ("AOB\0")
  - Support for program name, entry point, and code size
  - Version tracking and reserved fields for future expansion
- **AOB loader and executor**
  - `aob_load()` - Load and validate AOB files from filesystem
  - `aob_execute()` - Execute AOB binaries in kernel mode
  - `aob_unload()` - Clean up after execution
- **Shell integration**
  - Automatic detection of `.aob` files
  - Execute binaries by typing filename: `hello.aob`
  - Support for raw `.bin` files (no header required)
  - Error handling for invalid or missing executables
- **aobcompile tool**
  - Command-line tool to create AOB files from raw binaries
  - Usage: `aobcompile input.bin output.aob [program_name]`
  - Validates code size and adds proper header
- **Example programs**
  - `hello.asm` - Simple "Hello from AOB!" example
  - Documentation on writing AOB programs
  - Build instructions and format specification

### Changed
- Kernel version bumped to 1.0.0 (major milestone!)
- Shell now checks for executables before showing "Unknown command"

### Technical Details
- AOB files loaded into 16KB buffer
- Programs execute in kernel mode (ring 0)
- Direct VGA buffer access at 0xB8000
- Programs must return with `ret` instruction
- Maximum code size: ~16KB (minus header for AOB)

## [0.9.0] - Full Subdirectory Support

### Added
- **Full subdirectory support in FAT12 filesystem**
  - Create directories inside other directories
  - Navigate directory tree with `cd`
  - Create and edit files in subdirectories
  - Delete files and directories from any location
  - Directory cluster tracking and traversal
- **Enhanced directory operations**
  - `fat12_load_directory()` - Load directory entries from any cluster
  - `fat12_write_directory()` - Write directory entries to any cluster
  - Current directory cluster tracking (`current_dir_cluster`)
  - All file operations work in current directory context

### Changed
- File and directory operations now work in current directory instead of root only
- `ls` command shows contents of current directory
- `mkdir`, `touch`, `edit`, `rm`, `rmdir` all work in subdirectories
- Improved error messages for file operations

### Technical Details
- Directory entries stored in clusters (16 entries per 512-byte sector)
- Cluster chain traversal for large directories
- Automatic root directory synchronization
- Current directory state maintained across operations

## [0.8.0] - 2026-03-08

### Added
- **Multi-Cluster File Support**
  - Files can now be larger than 512 bytes
  - Cluster chain traversal for reading and writing
  - Automatic cluster allocation for large files
  - Maximum file size increased to 4096 bytes (8 clusters)
  - Editor buffer increased to 4KB

### Changed
- `fat12_create()` now allocates multiple clusters for large files
- `fat12_read()` follows cluster chains to read entire files
- File size limit increased from 512 bytes to 4096 bytes
- Editor can now handle files up to 4KB

### Technical
- Implemented cluster chain allocation algorithm
- Added cluster chain traversal in read operations
- Automatic cleanup of partial allocations on failure
- FAT table properly links clusters in chain
- EOF marker (0xFFF) set on last cluster

### Fixed
- Files larger than 512 bytes now work correctly
- Cluster chains properly managed in FAT table

## [0.7.1] - 2026-03-08

### Added
- **Directory Support**
  - `mkdir` command - Create directories
  - `rmdir` command - Remove directories
  - `cd` command - Change current directory
  - `pwd` command - Print working directory
  - Directory tracking in FAT12 filesystem
  - Visual distinction for directories in `ls` command ([DIR] marker)
  - Support for special paths: `/` (root) and `..` (parent)

### Changed
- `ls` command now shows directories with blue [DIR] marker
- FAT12 filesystem tracks current working directory
- File info structure includes `is_directory` flag

### Technical
- Added `fs_mkdir()`, `fs_rmdir()`, `fs_chdir()`, `fs_getcwd()` to filesystem API
- Implemented FAT12 directory operations
- Added current directory tracking variable
- Directory entries use FAT12_ATTR_DIRECTORY attribute
- ramfs stubs for directory operations (not fully functional)

## [0.7.0] - 2026-03-08

### Added
- **OS Installer System**
  - Minimal installer for installing AO OS to disk
  - Disk detection and validation
  - Disk preparation (clearing sectors)
  - FAT12 filesystem formatting
  - Kernel installation to disk
  - Bootloader installation
  - Interactive confirmation prompt
  - Colored status messages
  - Step-by-step installation process
  - `install` shell command

### Features
- **Installer Components**:
  - `installer_detect_disk()` - Detects ATA disk
  - `installer_prepare_disk()` - Clears first 10 sectors
  - `installer_format_filesystem()` - Creates FAT12 filesystem structure
  - `installer_install_kernel()` - Writes kernel to disk
  - `installer_install_bootloader()` - Installs bootloader to MBR
  - `installer_run()` - Orchestrates full installation

### Technical
- Created `kernel/installer/` directory for installer code
- Added `installer.h` header with installer API
- Implemented complete FAT12 filesystem creation
- Boot sector with BPB (BIOS Parameter Block)
- Dual FAT tables (FAT1 and FAT2)
- Root directory initialization
- User confirmation system with keyboard input
- Error handling for all installation steps

### Structure
- Organized installer in separate module
- Clean separation of concerns
- Modular installation steps
- Comprehensive error reporting

## [0.6.1] - 2026-03-08

### Added
- **Enhanced Text Editor**
  - Live status bar showing cursor position (line:column)
  - Character counter (current/max)
  - Save indicator (shows "SAVED" when file is saved)
  - Ctrl+S to save without exiting
  - Beautiful box-drawing UI with borders
  - Real-time position tracking
  - Buffer usage indicator
  - Professional layout with help text

### Changed
- Editor now shows line and column numbers in real-time
- Status bar updates on every keystroke
- Improved visual design with Unicode box characters
- Better user feedback for save operations

### Technical
- Added `terminal_get_row()`, `terminal_get_column()`, `terminal_set_cursor()` functions
- Implemented live cursor position tracking
- Status bar rendering system
- Ctrl+S keyboard shortcut support

## [0.6.0] - 2026-03-08

### Added
- **FAT12 Filesystem Support**
  - Read files from FAT12-formatted disks
  - Parse FAT12 boot sector and BPB (BIOS Parameter Block)
  - Read FAT table and root directory
  - Navigate cluster chains
  - File listing from disk
  - Automatic filesystem detection (FAT12 or ramfs fallback)
  - Foundation for persistent storage

### Changed
- Version bumped to 0.6.0 (major milestone: disk filesystem)
- Filesystem abstraction now detects FAT12 and uses it if available
- Falls back to ramfs if no FAT12 disk detected
- `ls` command shows files from disk if FAT12 available
- `cat` command reads files from disk if FAT12 available

### Technical
- Implemented FAT12 BPB parsing
- Implemented cluster chain traversal
- Implemented directory entry parsing
- FAT12 write operations planned for future release
- Hybrid mode: read from FAT12, write to ramfs (temporary)

### Limitations
- FAT12 write/delete not yet implemented (read-only for now)
- Maximum file size: 512 bytes for display
- Single cluster files only (multi-cluster support planned)

## [0.5.2] - 2026-03-08

### Added
- **Filesystem abstraction layer**
  - Generic filesystem interface: `fs_init()`, `fs_create()`, `fs_read()`, `fs_delete()`, `fs_list()`
  - Decouples applications from specific filesystem implementations
  - Shell and editor now use `fs_*` functions instead of `ramfs_*`
  - Easy to add new filesystems (FAT, ext2, etc.) without changing applications
  - Clean separation of concerns

### Changed
- Version bumped to 0.5.2
- Shell commands now use filesystem abstraction
- Editor now uses filesystem abstraction
- Kernel initialization uses `fs_init()` instead of `ramfs_init()`

### Technical
- Created `fs.h` and `fs.c` abstraction layer
- ramfs is now a backend implementation
- Future filesystems can be swapped by changing fs.c implementation

## [0.5.1] - 2026-03-08

### Added
- **Editor scrollback support**
  - PageUp/PageDown scrolling in text editor
  - View content that scrolled off screen while editing
  - Same 1-line scrolling as terminal
  - Updated editor header to show scroll instructions

### Changed
- Version bumped to 0.5.1
- Editor now supports terminal scrollback navigation

## [0.5.0] - 2026-03-08

### Added
- **Terminal scrollback buffer**
  - 1000 lines of history (80x1000 character buffer)
  - PageUp to scroll up (1 line at a time)
  - PageDown to scroll down (1 line at a time)
  - View previous output that scrolled off screen
  - Automatic scroll to bottom when typing
  - Color preservation in scrollback
  - Ring buffer when history limit reached

### Changed
- Version bumped to 0.5.0 (major feature: scrollback)
- VGA driver refactored to use buffer-render architecture
- Terminal no longer writes directly to VGA memory
- All output goes through terminal buffer first

### Technical
- Separated display buffer from VGA memory
- Implemented terminal_render() for buffer-to-VGA copying
- Added scroll_offset tracking for view position
- Automatic buffer shifting when history limit reached

## [0.4.2] - 2026-03-08

### Added
- **Simple text editor**
  - Edit files directly in the OS with `edit <filename>`
  - Maximum 512 bytes (same as ramfs file limit)
  - Basic operations: type, Enter for newline, Backspace to delete
  - ESC to save and exit
  - Loads existing files for editing
  - Perfect for testing filesystem and keyboard input
  - No arrow keys, no menus - just simple text editing

### Changed
- Version bumped to 0.4.2
- Updated help command with edit

## [0.4.1] - 2026-03-08

### Added
- **rm command**
  - Remove files from RAM filesystem
  - Usage: `rm <filename>`
  - Important for testing file slot reuse
- **touch command**
  - Create empty files
  - Usage: `touch <filename>`
  - Cleaner than using `write` for empty files

### Improved
- **RAM Filesystem (ramfs)**
  - Automatic null terminator added after file data (if space available)
  - Better text file handling for `cat` command
  - Size overflow properly validated (returns error for >512 bytes)
  - File overwrite works correctly when writing to existing files

### Changed
- Version bumped to 0.4.1
- Updated help command with rm and touch

## [0.4.0] - 2026-03-08

### Added
- **RAM Filesystem (ramfs)**
  - In-memory filesystem with 16 file slots
  - Maximum file size: 512 bytes
  - Maximum filename length: 32 characters
  - File operations: create, read, delete, list
- **ls command**
  - List all files in RAM filesystem
  - Shows filename and size in bytes
- **cat command**
  - Display file contents
  - Usage: `cat <filename>`
- **write command**
  - Create or overwrite files
  - Usage: `write <filename> <content>`
  - Content can include spaces

### Changed
- Version bumped to 0.4.0 (major feature: filesystem)
- Updated help command with filesystem commands

## [0.3.5] - 2026-03-08

### Added
- **diskinfo command**
  - Display ATA disk controller status
  - Shows controller port, availability, mode (PIO), and addressing (LBA28)
  - Helpful for checking if disk is detected
- **sconsole command**
  - Check serial console status with `sconsole --status`
  - Shows COM1 port configuration (baud rate, data bits, parity, stop bits)
  - Displays initialization status
  - Reminds about QEMU `-serial stdio` flag

### Changed
- Version bumped to 0.3.5
- Updated help command with new commands

## [0.3.4] - 2026-03-08

### Added
- **ATA PIO disk driver**
  - Primary ATA controller support (0x1F0-0x1F7 ports)
  - Sector read function: `ata_read_sector(lba, buffer)`
  - Sector write function: `ata_write_sector(lba, buffer)`
  - LBA28 addressing mode (supports up to 128GB disks)
  - Status checking and error handling
  - First step towards filesystem support

### Changed
- Version bumped to 0.3.4
- Kernel can now read and write disk sectors directly

## [0.3.3] - 2026-03-08

### Added
- **Kernel logging system**
  - Log levels: INFO, WARN, ERROR, DEBUG
  - Colored output for each log level (green, yellow, red, cyan)
  - Helper functions: klog_info(), klog_warn(), klog_error(), klog_debug()
  - Used during kernel initialization for debugging
  - Outputs to both VGA and serial console
- **Serial console (COM1)**
  - COM1 serial port driver for debugging
  - Serial output integrated with klog system
  - Use `qemu-system-i386 -serial stdio` to see kernel logs in terminal
  - Very useful for kernel debugging
- **Sysinfo command**
  - Display CPU vendor using CPUID instruction
  - Show RAM size
  - Display system uptime
  - Show OS version

### Changed
- Version bumped to 0.3.3
- Kernel initialization now shows detailed boot messages with klog
- QEMU run commands now include `-serial stdio` for serial console output

## [0.3.2] - 2026-03-08

### Added
- **PIT timer driver**
  - Programmable Interval Timer (PIT) initialization
  - System tick counter at 100 Hz
  - Timer interrupt handling (IRQ0)
- **Interrupt Descriptor Table (IDT)**
  - IDT initialization and management
  - PIC remapping for proper IRQ handling
  - Interrupt handler stubs in assembly
- **Uptime command**
  - `uptime` command to display system uptime
  - Human-readable format (days, hours, minutes, seconds)
  - Real-time tick counting

### Changed
- Version bumped to 0.3.2
- Kernel now initializes IDT and timer on boot
- Interrupts enabled for timer functionality

## [0.3.1] - 2026-03-08

### Added
- **Command history**
  - Up/Down arrow key navigation through command history
  - Stores last 10 commands
  - Prevents duplicate consecutive commands in history
  - Arrow key detection in keyboard driver (KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT)

### Changed
- Version bumped to 0.3.1
- Enhanced keyboard driver to detect extended keys (arrow keys)

## [0.3.0] - 2026-03-08

### Added
- **Physical memory manager**
  - Heap allocator with 1 MB heap space
  - `kmalloc()` function for dynamic memory allocation
  - `kfree()` function for memory deallocation
  - Block-based memory management with merging of free blocks
  - Memory usage tracking (used/free memory)
- **Memory command**
  - `mem` command to display memory usage statistics
  - Shows total heap, used memory, and free memory
  - Human-readable format (bytes, KB, MB)
- **Memory safety**
  - Double-free detection with kernel panic
  - Invalid pointer detection
  - Automatic memory block merging

### Changed
- Version bumped to 0.3.0
- Kernel now initializes memory manager on boot

## [0.2.1] - 2026-03-08

### Added
- **Kernel panic system**
  - `panic()` function for fatal errors
  - Displays error message and halts CPU
  - Colored panic screen (red background with white/yellow text)
  - `panic_assert()` function for assertion failures
  - `PANIC()` and `ASSERT()` macros for easy use
- **Kernel version system**
  - New `version.h` header with version constants
  - `kernel --version` or `kernel -v` command to display kernel information
  - Version information includes: version number, codename, build date
  - Colored output for kernel version display
- **Blinking hardware cursor**
  - VGA hardware cursor that blinks automatically
  - Cursor follows typing in real-time
  - Updates on all terminal operations (typing, backspace, newline, clear)

### Changed
- Updated `help` command to include `kernel` command
- Version bumped to 0.2.1 (codename: Aurora)

## [0.2.0] - 2026-03-08

### Added
- **Color support** throughout the OS
  - VGA driver now supports 16 foreground and background colors
  - Colored welcome banner
  - Colored command prompt (green)
  - Colored error messages (red)
  - `color` command to change terminal colors dynamically
- **System commands**
  - `reboot` - Reboot the system using keyboard controller
  - `shutdown` - Shutdown the system using ACPI
- **Improved code organization**
  - Separated commands into `kernel/shell/commands.c`
  - Created system utilities in `kernel/system/system.c`
  - Added `io.h` for port I/O operations
  - Added `commands.h` and `system.h` headers
- Enhanced `about` command with colored output
- Enhanced `help` command with color information

### Changed
- Reorganized project structure for better maintainability
- Updated Makefile to support new file structure
- Improved shell prompt with color
- Version bumped to 0.2.0

### Technical Details
- Implemented `vga_entry_color()` as public API
- Created modular command system for easy expansion
- Added hardware I/O abstraction layer

## [0.1.0] - 2026-03-08

### Added
- Initial release
- Multiboot-compliant bootloader
- 32-bit protected mode kernel
- VGA text mode driver (80x25)
- PS/2 keyboard driver with shift key support
- Basic shell with command parsing
- Commands: help, clear, echo, about
- String utility functions
- Build system with Makefile
- Documentation (README.md, BUILD.md, CONTRIBUTING.md)
- Git configuration (.gitignore, .editorconfig)
- MIT License
