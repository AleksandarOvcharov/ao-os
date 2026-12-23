# AODE, part 2: make it safe, put it in order, polish it

Status: all three stages are done. "Not in this part" near the end lists what is still open.

Instructions for **agent 2**. Part 1 (the desktop itself) is finished and in `main`.
This part adds little that is new. It has three stages, always in this order:

| Stage | What | Why in this order |
|-------|------|-------------------|
| **A. Safe** | fix what can freeze, lose data or lock the user out; add checks that catch mistakes | the later stages move a lot of code, and need a net under them |
| **B. In order** | split files and folders the way the rest of the kernel does it | no behavior changes, so any difference is a mistake |
| **C. Polish** | small things the user sees | built on clean code |

Finish a stage, run every test, push, and tell the user, before you start the next one.
The user may have it reviewed in between.

## 1. Where you work

    git fetch origin
    git checkout -b aode-polish origin/main

- **Everything goes on `aode-polish`.** Never commit to `main`, `aode` or `aode-ui`.
- Ask the user once, before your first push, whether you may push to `origin aode-polish`. Never
  force-push, never push another branch, never merge into `main`. Agent 1 reviews and merges.
- No other agent edits the code while you work, so this time you may edit every file. The old
  list of "your files" and "agent 1's files" no longer applies.
- This file is your first commit, if it is not in the branch yet:
  `Plan the second part of AODE`.

Read first: `documentation/AODE.md`, `documentation/AODE_APPS.md`, `kernel/aode/wm.h`,
`kernel/aode/aode_internal.h`, `include/aode.h`.

## 2. Rules

**Commits**
- One checked change, one commit. In English, saying what changed for the user or the code:
  `Refuse to install from inside the desktop`, not `fix bug`.
- No "Co-Authored-By" line.
- A bug fix and its test go in the same commit.
- **Moving code and changing code are never in the same commit.**
- Every commit builds without warnings. Never commit `build/`, `*.iso`, `*.img`, `*.log` or `*.aob`.

**Code**
- A monolithic, modular kernel: one job per file, one subsystem per folder.
- The smallest code that fully works. No options, layers or helpers "for later".
- Programs are only `.aob`, written in C against `include/ao.h`. No libc, no ELF.
- AO OS stays a terminal system first. The desktop stays optional and off by default.
- Classic look: grey 3D boxes, blue selection, the 8x16 font. No animation, no transparency.

**Two kinds of findings below**
- **[seen]**: agent 1 made it happen, or measured it.
- **[read]**: found by reading the code. Make it happen first, in a test if you can. If you cannot,
  and reading says it is no problem after all, leave the code alone and say so in your report.

## 3. Tests: run all of them before each push

Flags for Linux or WSL without `x86_64-elf-gcc`:

    FLAGS="-march=x86-64 -fno-stack-protector -fcf-protection=none -fno-asynchronous-unwind-tables"
    export AO_CC="gcc $FLAGS -fno-pie -no-pie" AO_NM=nm

    make CC="gcc $FLAGS" LD=gcc OBJCOPY=objcopy iso
    make test-kernel test-aode test-fat test-ramfs test-shell test-net test-tls
    make CC="gcc $FLAGS" LD=gcc OBJCOPY=objcopy test-qemu
    make CC="gcc $FLAGS" LD=gcc OBJCOPY=objcopy test-qemu-aode

After a small change, run the test that covers it. Run everything at least once per push.
Stop only the QEMU processes you started.

---

# Stage A: make it safe

## A1. `install` inside the desktop freezes the system  [seen] - do this first

**What happens:** start `aode`, type `install`, answer `y`. Within a second everything stands still.
`cmd_install()` (`kernel/shell/commands/fs/mount.c`) takes `fs_lock()` and then asks questions. The
desktop reads `/aode.cfg` every second and waits for that lock. But only the desktop passes keys on to
the terminal, so the installer never gets its answer. Both wait for each other.

**Do:**
1. `cmd_install()`: if `aode_active()`, print `Leave the desktop first: aode exit` and return,
   before any question. The disk is formatted here; nothing else should be running.
2. The desktop must not wait for a busy disk just to look at its settings. Add `int fs_try_lock(void)`
   beside `fs_lock()` in `kernel/fs/fs.c`. In `every_second()` skip the read when it fails and
   try again a second later.
3. Look for other places that wait for a key while they hold `fs_lock()`. Fix them the same way.

**Test** (in `tools/tests/qemu_aode.py`): in the desktop, `install` prints the message, and the
desktop still reacts afterwards.

**Commits:** `Refuse to install from inside the desktop`, `Do not stop the desktop while the disk is busy`

## A2. A desktop that crashes at boot locks the user out  [read]

With `boot=1`, `kernel_main()` starts the desktop at every boot. If it crashes there, the machine can
no longer reach the shell, and `aode boot off` can never be typed.

**Do:** before `aode_start()` at boot, print `Starting the desktop. Press Esc for the shell.` and wait
one second for the key. Esc: stay in the shell. Do not change the file.

**Test:** in the `install` part of `qemu_aode.py`, boot once more, press Esc, check for the prompt.

**Commit:** `Let Esc keep the desktop from starting at boot`

## A3. A program can get two windows  [read]

`window_of()` walks the window list. `have_window()`, `aode_window()` and `aode_has_window()` in
`program.c` call it with interrupts on, so the desktop can reorder the list in the middle of the walk.
The program's own window is then missed and a second one is opened. `wm.h` already says that
interrupts must be off for this call.

**Do:** one small `static int has_window(void)` in `program.c` that turns interrupts off around
`window_of()`. Use it in all three. In `window_open()` refuse a second window for the same `pid`,
inside the part that already runs with interrupts off. The terminal is `pid` 0 and opens once.

**Test:** `make test-qemu-aode`, plus a host test of `window.c` (see A7).

**Commit:** `Never give a program two windows`

## A4. Saving can cut a file short  [read]

`notepad` and `settings` open the file for writing, which empties it, and then write. With a full disk,
or a power cut in between, the old text is gone. `fat_create()` and `ramfs_create()` already do it
right when they get the whole text at once: new data first, the old data freed only after that.

**Do:** a system call `SYS_WRITE_FILE` (54) and `ao_write_file(name, data, len)` that check the
pointers and call `fs_create()`. Put the number in both `include/syscall.h` and `include/ao.h`. Use it in
`notepad.c` and `settings.c`. Correct the sentence about a full disk in `AODE_APPS.md`.

**Test:** in `tools/tests/user/files.c`, fill the disk image, try to save a larger text over an
existing file, and check that the call fails and the old text is still there.

**Commits:** `Add ao_write_file, which keeps the old file if the new one does not fit`,
`Save in notepad and settings without risking the old file`

## A5. `reboot` and `shutdown` throw away unsaved text  [read]

"Exit to shell" waits for programs with unsaved text. `reboot` and `shutdown`, typed in the desktop's
terminal, do not.

**Do:** if `aode_active()`, both commands first ask the desktop to end, exactly as `aode exit` does, and
go on once it has ended. If a program stays because the user pressed Cancel, print
`A program is still open.` and do not reboot.
**Careful:** the commands run in the shell, so wait with `process_sleep_ticks()`. Never spin.

**Test:** notepad with unsaved text, `reboot`, Esc: the desktop and the text are still there.

**Commit:** `Ask programs to close before a reboot or a shutdown`

## A6. A kernel stack can overflow without anyone noticing  [read, sizes seen]

Each process has 16 KiB of kernel stack, and below it lies the next process's. Nothing notices an
overflow. The largest frames, measured with `-fstack-usage`:

| Function | Bytes |
|----------|-------|
| `process_setup_user_args` (called by `aob_start`) | 4144 |
| `net_http_get` | 2416 |
| `aob_start` | 2304 |
| `net_dns_resolve_for` | 1840 |
| `mont_exp`, `mont_inverse` | about 1570 |

**Do:**
1. `process_create()` writes a fixed 64-bit value at the bottom of each kernel stack. The scheduler
   checks it when it leaves a process, and calls `panic("Kernel stack overflow")` if it changed.
2. `process_setup_user_args()`: do not keep a whole page on the stack. Write the parts with
   `process_write_user()`. Keep its limits: 16 arguments, one page.
3. `tcp/output.c:13` has an array whose size is only known while running. Give it its fixed maximum.
   Then add `-Wvla -Wframe-larger-than=2560` to the kernel's `CFLAGS`.

**Commits:** `Stop with a message when a kernel stack overflows`,
`Keep program arguments off the kernel stack`, `Warn about large and variable stack frames`

## A7. A stronger net under the tests

1. **Memory checkers.** All seven host tests already pass with
   `HOST_CC="gcc -g -fsanitize=address,undefined"` [seen]. The one complaint: `dns.c:72-79` and
   `dhcp/message.c:58` read 16- and 32-bit numbers from odd addresses. x86 allows that, C does not.
   Read them with `memcpy` through one shared helper in `kernel/net/core/util.c`. Then make CI run the
   host tests with the checkers and `UBSAN_OPTIONS=halt_on_error=1`.
2. **Warnings are errors in CI:** add `-Werror` to `FLAGS` in `ci.yml` only, so a newer compiler on
   someone's computer does not stop their build.
3. **CI for this branch:** `push: branches: [main, 'aode-*']`.
4. **A host test for the window list.** `window.c` has the most rules and no host test. Compile it with
   stand-ins for `pmm_alloc_pages` and the interrupt functions, and check: order and focus after open,
   activate, minimize and remove; the limit of eight; one window per program; sizes at 0, 1, 96, the
   screen's and larger; full event and key queues; moves folded into one; `closing` reset by a key.
5. **Memory test in QEMU:** start and leave the desktop 20 times, reading the kernel variable
   `free_pages`. It must end where it began (run one shell command first, that clears dead processes).

**Commits:** one for each number.

## A8. One program can take every file handle  [read]

`fd_table` (`kernel/syscall/files.c`) has 16 places for all programs together. One program that opens
16 files stops notepad, files and settings from opening anything.

**Do:** 32 places, at most 8 for one process. Check first that no bundled program needs more.
**Test:** in `tools/tests/user/files.c`: the ninth `ao_open` fails, and works again after an `ao_close`.
**Commit:** `Keep one program from taking every file handle`

## A9. Drawing with interrupts off: measure, then decide  [read]

`draw()` in `program.c` and `window_resize()` copy whole surfaces with interrupts off. At 1920x1080
that is 8 MB. A long pause loses timer ticks (one each 10 ms) and mouse movement.

**Do:** measure the longest pause with `rdtsc` at 1920x1080. Below 2 ms: write the number in
`AODE.md` and change nothing. Above: draw 64 rows at a time and look up the window again for each piece.
Remove the measuring code before you commit.

**Stage A is done when** every test passes with the checkers on, CI is green for the branch, and
`install`, Esc at boot, a full disk and `reboot` with unsaved text all behave as written above.

---

# Stage B: put it in order

**Nothing the user sees changes in this stage.** If a test needs a different expected result, you made
a mistake. Changed paths in test scripts are fine.

How to move code safely:
1. Use `git mv` for whole files, so the history stays.
2. Move functions unchanged. No renaming and no "small improvements" on the way.
3. Look at `git diff --color-moved` before each commit: nearly everything must show as moved.
4. Build, run `test-aode` and `test-qemu-aode`, commit. Then the next step.

## B1. Folders for `kernel/aode/`

Today it is 15 files in one folder. `kernel/fs`, `kernel/net` and `kernel/shell` have a folder for each
job. AODE gets the same:

    kernel/aode/
      aode_internal.h        shared by all of AODE, included as "../aode_internal.h"
      core/
        aode.c               start, main loop, active, abandon
        quit.c               aode_quit, may_quit, end_programs, sweep
        launch.c             aode_launch
        config.c             /aode.cfg, aode_boot_wanted, aode_set_boot
      draw/
        canvas.c             rectangles, text and pictures in memory
        compose.c            what changed, and copying it to the screen
      wm/
        wm.h                 private to the window manager and its users
        window.c             open, remove, resize and the surface
        stack.c              order, focus, wm_list, wm_activate, wm_minimize
        queue.c              events and keys that wait, window_ask_close
        frame.c              border, title and buttons
        input.c              who gets a key or a mouse event
      desktop/
        desktop.c  icons.c   wallpaper and icons
        taskbar.c            the bar, window buttons, clock
        menu.c               the start menu
      programs/
        syscalls.c           today's program.c: what a program's calls mean
        termwin.c            the terminal's window

- The Makefile already compiles `kernel/*/*/*.c`. Only `tools/tests/test-aode.sh` names the paths.
- Follow the way `kernel/fs/pseudo/` includes `"../fs_internal.h"`. Add no new `-I` option.
- `window.c`, `stack.c` and `queue.c` share the list. Its variables live in `stack.c`; the others use
  functions declared in `wm.h`. Do not make the variables global to all of AODE.
- `static` functions that are now needed in a second file are declared in `wm.h` or
  `aode_internal.h`, with one line on what they do.
- Delete `parts.c`: its stand-ins were for part 1, and every one of them has a real function now.
  Take `__attribute__((weak))` out with it.
- **Every pointer and every "interrupts off" comment moves with its function.** Those comments are
  the rules for who may touch what.

**Commits**, in this order:
1. `Remove AODE's stand-ins, now that every part is real`
2. `Sort AODE's files into folders` (only `git mv` and include lines)
3. `Split AODE's window list into window, stack and queue`
4. `Split starting, leaving and launching in AODE`
5. `Give the start menu its own file`

## B2. The rest of the kernel, only where AODE made it untidy

| Now | Goes to | Commit |
|-----|---------|--------|
| `sys_window`, `sys_window_size` in `syscall/gfx.c` | `syscall/window.c` | `Give the window system calls their own file` |
| `cmd_aode` in `shell/commands/general.c` | `shell/commands/aode.c` | `Give the aode command its own file` |
| `cmd_install` in `shell/commands/fs/mount.c` | `shell/commands/install.c` | `Move the install command out of the mount commands` |
| `cmd_help` in `general.c` (75 lines of text) | `shell/commands/help.c` | `Give help its own file` |
| `cmd_calc` in `general.c` | `shell/commands/calc.c` | `Give calc its own file` |
| `if (!aode_active()) klog_info(...)` in `process/create.c` | nowhere: write that line to the serial log only, always, and drop the include | `Keep the process code independent of the desktop` |

`process/lifecycle.c` keeps its call to `aode_process_gone()`: it works like `net_release_owner()` there.
The last row is the only one with a visible change: the shell no longer prints
`[INFO] Process created` before each program. Tell the user about it.

## B3. The installer

- `installer_install_kernel()` and `installer_install_bootloader()` only print a line. Make them two
  lines of text in `run_install()`.
- `choose_filesystem()` and `run_install()` have several statements on one line. One per line.
- The two `extern` declarations inside `run_install()` become includes of the headers that have them.

**Test:** install on FAT12, FAT16 and FAT32, and boot each one. This is the code that erases disks, so
all three, every time you change it. Use only disk images in `build/`, never a real disk.
**Commit:** `Tidy the installer's dialogue`

## B4. What to leave alone

Do not split or restyle these. They are long because of data or because they do one job, or they are
risky and nobody needs the change: `net/tls/*`, `crypto/*`, `memory/vmm.c`, `fs/fat/*`, `editor.c`,
`boot/`, `bootloader/`, `include/ao.h`, `include/aoui.h`, `icons.c`.

**Stage B is done when** `git diff` from the end of stage A shows no new behavior except the log line,
no file in `kernel/aode/` is over about 200 lines (`icons.c` may be), and all tests pass.

---

# Stage C: polish

Each one is small and its own commit. Do them in this order, and stop when the user says it is enough.

1. **Say why a program did not start.** `desktop.c` and `taskbar.c` ignore the answer of
   `aode_launch()` [seen in the code], so a double click can do nothing at all. Show a short text in the
   bar for three seconds: `The terminal is busy`, `Not found: paint`, or `No room for another program`.
   `aode_launch()` needs different answers for these.
   `Tell the user when a program does not start`
2. **A start menu that makes sense.** It lists `wc`, `grep`, `sort`, `head`, `tail` and `find`, which only
   print how to use them. List the programs with `AOB_FLAG_WINDOW` (the header is at the start of
   `apps[i].data`), then `fm`, a line, `Terminal` (brings its window to the front), a line, and then
   `Exit to shell`, `Restart` and `Shut down`. The last two work as in A5.
   `Show only programs that can be used from the start menu`
3. **The menu by keyboard.** Ctrl+Esc opens it; the arrows, Enter and Esc work in it. Everything in
   the desktop can then be done without a mouse, which matters where the mouse does not work.
   `Open the start menu with Ctrl+Esc`
4. **The file's name in notepad's title.** `ao_window_title(title)`, a system call (55), so the bar shows
   which notepad is which. Cut to 31 characters, like `ao_window`.
   `Show the file's name in notepad's title`
5. **Keep windows reachable.** A window can be dragged until its title is off the left or right side, or
   under the bar. Keep at least 40 pixels of the title on the screen and above the bar.
   `Keep every window's title within reach`
6. **Paths with spaces in `files`.** A program in a folder with a space in its name does not start,
   because the command is cut at the first space. Let double quotes keep a path together in
   `process_setup_user_args()` and `sys_spawn()`, and let `files` use them.
   Test an unclosed quote and an empty pair.
   `Accept quoted paths when starting a program`
7. **Clean the documents.**
   - `FEATURES.md`: add AODE, and remove what is done from the lists (pipes, VESA graphics).
   - `CONTRIBUTING.md`: the Makefile finds new files by itself; list every test.
   - `AODE.md`: the new folders. `AODE_APPS.md`: the new calls. `CHANGELOG.md`: one section for this part.
   `Bring the documents up to date`

## Not in this part

Do not start these, even if they look easy. Each needs its own plan, and the user decides:
Cyrillic and a Bulgarian keyboard, copy and paste, several terminal windows, USB, image files,
themes, sound, SMEP and SMAP.

---

# 4. When something goes wrong

- **A test fails only sometimes:** that is a real problem, usually two processes meeting. Find the cause.
  Do not add a longer wait and do not run it again until it passes.
- **You cannot make a [read] problem happen:** say so, and add only the test.
- **A fix grows to more than about 150 lines:** stop, and tell the user what you found.
- **You find another bug:** if it can freeze the system, lose data or harm the disk, fix it in stage A with a
  test. Otherwise put it in your report.
- **The desktop is broken after a move in stage B:** go back to the last good commit with a new branch or
  `git revert`. Do not repair it with changes on top.

# 5. Your report at the end of each stage

Short, in the language the user writes in:
1. What works now that did not before.
2. The commits, one line each.
3. The tests you ran and their results. If one failed or was left out, say so.
4. Each [read] item: was it real?
5. What you did not check. Real hardware is always on this list unless the user tried it.
6. What agent 1 should look at most carefully in the review.
