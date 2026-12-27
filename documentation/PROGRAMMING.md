# Writing programs

AO OS runs `.aob` files. They are written in C against `include/ao.h`, built on your computer, and copied into AO OS.
There is no ELF support and no `fork`, by design.

- [Your first program](#your-first-program)
- [Where programs live](#where-programs-live)
- [Rights](#rights)
- [The C library](#the-c-library)
- [Text and keys](#text-and-keys)
- [Files and folders](#files-and-folders)
- [Memory](#memory)
- [Other programs, pipes and signals](#other-programs-pipes-and-signals)
- [Threads](#threads)
- [The network](#the-network)
- [Drawing, windows and sound](#drawing-windows-and-sound)
- [Good to know](#good-to-know)

Every function is described in the headers in `include/ao/`. The file format is in [AOB.md](AOB.md).

## Your first program

This is `examples/hello.c`:

```c
#include "ao.h"
#include "stdio.h"

AO_NEEDS(0);            /* no files, no network, no other programs */

int main(int argc, char** argv) {
    printf("Hello, %s!\n", argc > 1 ? argv[1] : "world");
    return 0;
}
```

**1. Build it.** Every `.c` file in `examples/` becomes an `.aob`:

```bash
make host-tools
make -C examples
```

**2. Offer it to AO OS.** On your computer, start a small web server in the project folder:

```bash
python -m http.server 8000 --directory examples
```

**3. Fetch and run it.** Start AO OS with `make run` and type:

```
wget http://10.0.2.2:8000/hello.aob hello.aob
hello Ana
```

It prints `Hello, Ana!`. A USB stick works too: copy the `.aob` to it and run it from `/usb`.

## Where programs live

| Folder | What it is for |
|--------|----------------|
| `examples/` | programs you build and copy yourself |
| `apps/terminal/` | programs for the terminal that come with AO OS |
| `apps/window/` | the same, with a window on the desktop |
| `apps/desktop/` | the desktop itself, see [AODE.md](AODE.md) |

A `.c` file in `apps/` is built with the next `make` and appears in `/bin`. A larger program is a folder with a `main.c`, like
`apps/window/browser/`. These programs are inside the kernel image, which must stay below 1 MB, so they should be small.

Other examples: `httpd.c` (a web server for up to 8 visitors at once), `fetch.c` (an HTTP and HTTPS client), `udpecho.c`,
`producer.c` and `consumer.c` (a pipe), `file.c` (arguments and colors).

## Rights

A program says once what it needs, and everything else fails:

```c
AO_NEEDS(AO_READ | AO_NET);
```

| Right | What it allows |
|-------|----------------|
| `AO_READ` | opening files, looking into folders |
| `AO_WRITE` | creating, changing and deleting files and folders |
| `AO_START` | starting programs, shared memory |
| `AO_NET` | the network |
| `AO_DISK` | installing AO OS on a disk |

The screen, the keyboard, the clock and memory are always allowed. A program that another one starts never gets more rights
than that one has. This limits what a mistake in a program can be used for. It does not protect from the program's author.
**Without this line a program may do everything.**

## The C library

A small library in `lib/` is linked in when you use it. Include `stdio.h`, `stdlib.h` or `string.h`:

| Header | Functions |
|--------|-----------|
| `stdio.h` | `printf`, `dprintf`, `snprintf`, `vsnprintf`, `puts`, `putchar` |
| `stdlib.h` | `malloc`, `calloc`, `realloc`, `free`, `atoi`, `exit` |
| `string.h` | `memcpy`, `memmove`, `memset`, `memcmp`, `strlen`, `strcmp`, `strncmp`, `strcpy`, `strcat`, `strchr` |

- There is no floating point, because programs run without SSE, and there is no `FILE*`.
- `printf` knows `%d %i %u %x %X %p %c %s %%` with width, `-`, `0`, a precision for `%s`, and `h`, `l`, `ll` and `z`.
- A program can also have `void _start(void)` instead of `main` and use only `ao.h`. It must then end with `ao_exit(code)`.

## Text and keys

| Function | What it does |
|----------|--------------|
| `ao_print`, `ao_println`, `ao_putchar`, `ao_printint` | print |
| `ao_setcolor(fg, bg)`, `ao_clear()` | color, empty screen |
| `ao_readline(buf, max)` | reads a line; -1 at the end of a pipe |
| `ao_getchar()` | waits for a key |
| `ao_getkey()` | the next key, or 0 without waiting |
| `ao_term_size(&cols, &rows)`, `ao_put_cell(...)` | for programs that use the whole text screen |

Text is UTF-8. A key is the number of its character; 0x80 to 0x9F are special keys such as `AO_KEY_UP`. `utf8_put` turns a
character into text and `utf8_next` reads one from it (`include/utf8.h`).

## Files and folders

| Function | What it does |
|----------|--------------|
| `ao_open(name)` | opens for reading: a handle, or -1 |
| `ao_open_mode(name, flags)` | `AO_O_READ`, `AO_O_WRITE` (empties the file), `AO_O_APPEND` |
| `ao_read`, `ao_fwrite`, `ao_seek`, `ao_close` | as usual |
| `ao_write_file(name, data, length)` | replaces a whole file. If it fails, the old one is still there |
| `ao_readdir_n(index, entries, count)` | up to 64 entries of the current folder |
| `ao_chdir`, `ao_getcwd`, `ao_mkdir`, `ao_rmdir` | folders |
| `ao_rename`, `ao_unlink` | rename, delete |
| `ao_disk(&total_kb, &free_kb)` | the size of the disk |

Handles 0, 1 and 2 are input, output and errors. Each can be the terminal, a file or a pipe.

## Memory

| Function | What it does |
|----------|--------------|
| `malloc` and friends | the usual way |
| `ao_sbrk(delta)` | moves the end of the heap, which can be up to 1 GB |
| `ao_mmap(file, size)` | up to eight extra pieces: a file, or zeros if `file` is 0 |
| `ao_shared(name, size)` | memory that several programs share under a name, up to 4 MB |
| `ao_munmap(start)` | gives a piece back |

Memory is taken when it is first touched, so it can run out at that moment, and the program then ends. Changes to a mapped
file are not saved.

## Other programs, pipes and signals

| Function | What it does |
|----------|--------------|
| `ao_spawn("name args")` | starts a child: its pid, or -1 |
| `ao_spawn_with(cmdline, in, out, errors)` | the same, with these handles as its input, output and errors |
| `ao_pipe(ends)` | a pipe: write to `ends[1]`, read from `ends[0]` |
| `ao_waitpid(pid, &status, options)` | waits for a child; option 1 only looks |
| `ao_kill(pid, signal)` | sends a signal to yourself or a child |
| `ao_signal(signal, handler)` | catches one |
| `ao_sleep_ticks(n)`, `ao_uptime()`, `ao_time(&t)` | time. A tick is 1/100 of a second |

Read what a child prints:

```c
int ends[2];
ao_pipe(ends);
int pid = ao_spawn_with("sort names.txt", -1, ends[1], 2);
ao_close(ends[1]);                              /* or reading never ends */
char buf[512];
int n;
while ((n = ao_read(ends[0], buf, sizeof buf)) > 0) ao_write(buf, (uint32_t)n);
ao_waitpid(pid, 0, 0);
```

Signals: `SIGINT` (Ctrl+C), `SIGTERM` (its window was closed), `SIGKILL` (cannot be caught), `SIGCHLD`, `SIGUSR1`, `SIGUSR2`.
A handler ends `ao_sleep_ticks`, `ao_waitpid`, `ao_accept`, `ao_poll` and receiving early.

## Threads

A program can have eight threads besides its first one. They run on several processors at the same time and share
everything except their stacks (256 KB each).

```c
static ao_mutex_t lock;                         /* all zero is a free one */
static int total;

static int work(void* arg) {
    ao_lock(&lock);
    total += *(int*)arg;
    ao_unlock(&lock);
    return 0;
}

int main(void) {
    int numbers[3] = { 1, 2, 3 }, threads[3];
    for (int i = 0; i < 3; i++) threads[i] = ao_thread_start(work, &numbers[i]);
    for (int i = 0; i < 3; i++) ao_thread_join(threads[i], 0);
    printf("%d\n", total);                      /* 6 */
    return 0;
}
```

To wait until something is so, use `ao_condition_wait` and `ao_condition_wake`. Below both are `ao_wait` and `ao_wake`, which
sleep on a word in memory. All of them work in shared memory too.

`ao_exit`, a fault or a deadly signal ends all threads. Signal handlers run in the first one.

## The network

| POSIX | AO OS |
|-------|-------|
| `getaddrinfo` | `ao_lookup` |
| `socket` + `connect` | `ao_connect_host`; `ao_connect_start` does not wait |
| `socket` + `bind` + `listen` | `ao_listen` |
| `socket` + `bind` for UDP | `ao_udp_open` |
| `accept`, `send`, `recv` | `ao_accept`, `ao_send`, `ao_recv` |
| `sendto`, `recvfrom` | `ao_send_to`, `ao_recv_from` |
| `close` | `ao_sockclose` |
| `poll`, `select` | `ao_poll`, up to 64 sockets |
| `O_NONBLOCK` | `ao_nonblocking` |
| `SO_RCVTIMEO`, `SO_SNDTIMEO` | `ao_sock_option` with `AO_RECV_TIMEOUT`, `AO_SEND_TIMEOUT` |

`ao_tls_connect(host, port)` opens a TLS connection with the certificate checked. Its socket works with `ao_send` and `ao_recv`
like any other, and `ao_tls_error` says what went wrong.

```c
int s = ao_tls_connect("example.com", 443);
if (s < 0) return 1;
const char* request = "GET / HTTP/1.0\r\nHost: example.com\r\n\r\n";
ao_send(s, request, ao_strlen(request));
char buf[1024];
int n;
while ((n = ao_recv(s, buf, sizeof buf)) > 0) ao_write(buf, (uint32_t)n);
ao_sockclose(s);
```

- Sockets are not file handles: `ao_read` and `ao_close` do not take them.
- `ao_recv` waits up to 10 seconds, and `ao_send` until the other side has everything, unless `ao_sock_option` says otherwise.
- For many connections, call `ao_nonblocking` on each and wait with `ao_poll`, as `examples/httpd.c` does. Sending over TLS
  always waits.
- `ao_resolve`, `ao_connect`, `ao_sendto` and `ao_recvfrom` are older and know only IPv4.

## Drawing, windows and sound

`ao_screen`, `ao_fill_rect`, `ao_draw_text`, `ao_draw_pixel` and `ao_blit` draw pixels, and `ao_mouse_event` gives the mouse. On the
desktop all of this is about the program's own window. Without the desktop it is the whole screen, so one program works in
both.

For buttons, lists and dialogs, include `aoui.h`. A complete program with a window, and how to add an icon, are in
[AODE_APPS.md](AODE_APPS.md#writing-a-program-with-a-window).

`ao_sound(frames, count)` plays 48,000 frames a second, each of two 16-bit numbers. Several programs can play at once.
`ao_beep(hz, hundredths)` is a simple tone.

## Good to know

- `ao_argc()` and `ao_argv(i)` give the arguments, at most 16.
- The stack can grow to 1 MB, and code and variables together to 64 MB.
- A fault ends only the program. The terminal and the serial port say what happened.
- `ps` and `tasks` show whether a program is still there.
- A system call is `int 0x80` with the number in `rax` and up to three values in `rbx`, `rcx` and `rdx`. The result is in
  `rax`. The numbers are in `include/ao/calls.h`.
