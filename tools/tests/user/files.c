/* File and heap syscalls, run inside AO OS: prints one line per check. */
#include "ao.h"

static int failures;

static void check(const char* name, int ok) {
    if (!ok) failures++;
    ao_print(name);
    ao_println(ok ? " ok" : " FAIL");
}

static char big[40000], back[40000];

/* "files.aob writer N": appends 100 lines of 10 bytes to shared.log, as does its twin. */
static void writer(char tag) {
    int fd = ao_open_mode("shared.log", AO_O_APPEND);
    char line[10];
    for (int i = 0; i < 9; i++) line[i] = tag;
    line[9] = '\n';
    for (int i = 0; fd >= 0 && i < 100; i++) {
        if (ao_fwrite(fd, line, 10) != 10) ao_exit(1);
        if (i % 10 == 0) ao_sleep_ticks(1);
    }
    ao_exit(fd < 0);
}

/* "files.aob ram": the same on a ramfs mounted at /ram (mount ramfs /ram), past 16 KiB. */
static void ram(void) {
    static char data[40000];
    for (int i = 0; i < (int)sizeof(data); i++) data[i] = (char)('a' + i % 23);
    int fd = ao_open_mode("/ram/big.dat", AO_O_WRITE), ok = fd >= 0;
    for (int at = 0; ok && at < (int)sizeof(data); at += 1000) ok = ao_fwrite(fd, data + at, 1000) == 1000;
    check("ram-write", ok && ao_seek(fd, 20000, 0) == 20000 && ao_fwrite(fd, "PATCH", 5) == 5 && ao_close(fd) == 0);
    for (int i = 0; i < 5; i++) data[20000 + i] = "PATCH"[i];
    fd = ao_open("/ram/big.dat");
    int total = 0, n, same = 1;
    while ((n = ao_read(fd, back + total, 4096)) > 0) total += n;
    for (int i = 0; i < total; i++) same = same && back[i] == data[i];
    check("ram-read", total == (int)sizeof(data) && same);
    check("ram-seek-end", ao_seek(fd, -5, 2) == (int)sizeof(data) - 5 && ao_read(fd, back, 9) == 5);
    ao_close(fd);
    fd = ao_open_mode("/ram/big.dat", AO_O_APPEND);
    check("ram-append", ao_fwrite(fd, "END", 3) == 3 && ao_close(fd) == 0);
    fd = ao_open("/ram/big.dat");
    check("ram-append-data", ao_seek(fd, 0, 2) == (int)sizeof(data) + 3 && ao_seek(fd, -3, 2) > 0 && ao_read(fd, back, 8) == 3 && back[0] == 'E');
    ao_close(fd);
    ao_print("ram done, failures: "); ao_putchar((char)('0' + failures)); ao_putchar('\n');
    ao_exit(failures);
}

void _start(void) {
    if (ao_argc() > 1 && ao_strcmp(ao_argv(1), "writer") == 0) writer(ao_argv(2)[0]);
    if (ao_argc() > 1 && ao_strcmp(ao_argv(1), "ram") == 0) ram();
    if (ao_argc() > 1 && ao_strcmp(ao_argv(1), "args") == 0)
        ao_exit(ao_argc() != 5 || ao_strcmp(ao_argv(2), "one two") || ao_strcmp(ao_argv(3), "") || ao_strcmp(ao_argv(4), "last  one"));
    for (int i = 0; i < (int)sizeof(big); i++) big[i] = (char)('a' + i % 23);

    /* write in pieces, read back whole */
    int fd = ao_open_mode("big.dat", AO_O_WRITE);
    int ok = fd >= 0;
    for (int at = 0; ok && at < (int)sizeof(big); at += 1000) ok = ao_fwrite(fd, big + at, 1000) == 1000;
    check("write", ok && ao_close(fd) == 0);

    fd = ao_open("big.dat");
    int total = 0, n;
    while ((n = ao_read(fd, back + total, 4096)) > 0) total += n;
    int same = total == (int)sizeof(big);
    for (int i = 0; same && i < total; i++) same = back[i] == big[i];
    check("read-all", same);

    /* more than the kernel takes over at once (64 KiB): all of it in one call, or none */
    static char huge[150000], again[150000];
    for (int i = 0; i < (int)sizeof huge; i++) huge[i] = (char)(i * 7 + (i >> 12));
    int whole = ao_open_mode("huge.dat", AO_O_WRITE), times = 0;
    while (ao_fwrite(whole, huge, sizeof huge) == (int)sizeof huge) times++;
    check("write-huge", times > 1 && ao_seek(whole, 0, 1) == times * (int)sizeof huge && ao_close(whole) == 0);
    whole = ao_open("huge.dat");
    same = ao_seek(whole, sizeof huge, 0) > 0 && ao_read(whole, again, sizeof again) == (int)sizeof again;
    for (int i = 0; same && i < (int)sizeof huge; i++) same = again[i] == huge[i];
    check("read-huge", same && ao_seek(whole, 0, 1) == 2 * (int)sizeof huge);
    ao_close(whole);
    ao_unlink("huge.dat");

    /* seek, then read from the middle; seeking while a write handle is open fails */
    check("seek", ao_seek(fd, 30000, 0) == 30000 && ao_read(fd, back, 100) == 100 && back[0] == big[30000]);
    check("seek-cur", ao_seek(fd, -50, 1) == 30050 && ao_read(fd, back, 1) == 1 && back[0] == big[30050]);
    check("seek-bad", ao_seek(fd, -1, 0) == -1);
    check("seek-end", ao_seek(fd, -10, 2) == (int)sizeof(big) - 10 && ao_read(fd, back, 100) == 10 && back[0] == big[sizeof(big) - 10]);
    check("read-past-end", ao_seek(fd, 100000, 0) == 100000 && ao_read(fd, back, 10) == 0);
    ao_close(fd);

    /* write in the middle, and past the end */
    fd = ao_open_mode("mid.dat", AO_O_WRITE);
    ao_fwrite(fd, "0123456789", 10);
    check("write-at", ao_seek(fd, 3, 0) == 3 && ao_fwrite(fd, "abc", 3) == 3 && ao_seek(fd, 8, 0) == 8 && ao_fwrite(fd, "WXYZ", 4) == 4);
    check("write-gap", ao_seek(fd, 100, 0) == 100 && ao_fwrite(fd, "q", 1) == -1);
    ao_close(fd);
    fd = ao_open("mid.dat");
    check("write-at-data", ao_read(fd, back, 20) == 12 && (back[12] = 0) == 0 && ao_strcmp("012abc67WXYZ", back) == 0);
    ao_close(fd);
    ao_unlink("mid.dat");

    /* append keeps the old data; write empties it */
    fd = ao_open_mode("big.dat", AO_O_APPEND);
    check("append", fd >= 0 && ao_fwrite(fd, "TAIL", 4) == 4 && ao_close(fd) == 0);
    fd = ao_open("big.dat");
    check("append-data", ao_seek(fd, (long)sizeof(big), 0) > 0 && ao_read(fd, back, 8) == 4 && back[0] == 'T' && back[3] == 'L');
    check("read-handle-cannot-write", ao_fwrite(fd, "x", 1) == -1);
    ao_close(fd);
    fd = ao_open_mode("big.dat", AO_O_WRITE);
    ao_close(fd);
    fd = ao_open("big.dat");
    check("truncate", ao_read(fd, back, 10) == 0);
    ao_close(fd);
    check("open-missing", ao_open("nothing.dat") == -1);
    check("append-creates", (fd = ao_open_mode("made.dat", AO_O_APPEND)) >= 0 && ao_close(fd) == 0 && ao_open("made.dat") >= 0);

    /* directories */
    check("mkdir", ao_mkdir("subdir") == 0);
    int seen_dir = 0, seen_file = 0, count = 0;
    ao_dirent_t e;
    while (ao_readdir(count, &e) == 1) {
        if (ao_strcmp(e.name, "subdir") == 0 && e.is_dir) seen_dir = 1;
        if (ao_strcmp(e.name, "big.dat") == 0 && !e.is_dir && e.size == 0) seen_file = 1;
        count++;
    }
    check("readdir", seen_dir && seen_file && ao_readdir(count, &e) == 0);
    static ao_dirent_t batch[32];
    check("readdir-batch", count <= 32 && ao_readdir_n(0, batch, 32) == count && ao_readdir_n(count, batch, 8) == 0
          && ao_readdir_n(count - 1, batch, 8) == 1);

    /* names are UTF-8: whole for ao_readdir(), cut between two letters for programs from before */
    char name[81];
    for (int i = 0; i < 80; i += 2) { name[i] = '\xD0'; name[i + 1] = '\xB6'; }
    name[80] = '\0';
    check("name-damaged", ao_write_file("\xC6.txt", "x", 1) == -1 && ao_write_file("a\xD0", "x", 1) == -1 && ao_open("\xC0\xAE") == -1);
    if (ao_write_file(name, "x", 1) == 0) {                 /* the ramfs has no names that long */
        ao_short_dirent_t cut;
        int whole = 0, before = 0;
        for (int i = 0; ao_readdir(i, &e) == 1 && syscall(SYS_READDIR, (uint64_t)i, (uint64_t)&cut, 1) == 1; i++) {
            whole |= ao_strcmp(e.name, name) == 0;
            before |= ao_strlen(cut.name) == 62 && cut.size == 1;
        }
        check("name-long", whole && before && ao_unlink(name) == 0);
    }
    check("unlink", ao_unlink("big.dat") == 0 && ao_open("big.dat") == -1 && ao_unlink("big.dat") == -1);
    ao_unlink("made.dat");

    /* our own directory: the shell's stays where it was */
    char cwd[64];
    check("getcwd", ao_getcwd(cwd, sizeof(cwd)) == 1 && cwd[0] == '/');
    fd = ao_open_mode("in.txt", AO_O_WRITE); ao_fwrite(fd, "hi", 2); ao_close(fd);
    check("chdir", ao_chdir("subdir") == 0 && ao_getcwd(cwd, sizeof(cwd)) > 1);
    ao_open_mode("inner.txt", AO_O_WRITE);
    int in_sub = 0, in_root = 0;
    for (count = 0; ao_readdir(count, &e) == 1; count++) {
        if (ao_strcmp(e.name, "inner.txt") == 0) in_sub = 1;
        if (ao_strcmp(e.name, "in.txt") == 0) in_root = 1;
    }
    check("cwd-readdir", in_sub && !in_root);
    check("chdir-back", ao_chdir("..") == 0 && ao_getcwd(cwd, sizeof(cwd)) == 1 && ao_chdir("nothere") == -1);
    fd = ao_open("in.txt"); check("cwd-open", fd >= 0 && ao_read(fd, back, 8) == 2); ao_close(fd);

    /* two writers appending to one file at once */
    ao_unlink("shared.log");
    int a = ao_spawn("files.aob writer A"), b = ao_spawn("files.aob writer B"), st = 0;
    ao_waitpid(a, &st, 0); ao_waitpid(b, &st, 0);
    fd = ao_open("shared.log");
    int got = fd >= 0 ? ao_read(fd, back, 4000) : -1, na = 0, nb = 0, clean = got == 2000;
    for (int i = 0; clean && i + 10 <= got; i += 10) {
        char t = back[i];
        for (int j = 1; j < 9; j++) clean = clean && back[i + j] == t;
        clean = clean && back[i + 9] == '\n';
        na += t == 'A'; nb += t == 'B';
    }
    check("two-writers", clean && na == 100 && nb == 100);
    ao_close(fd); ao_unlink("shared.log"); ao_unlink("in.txt");

    /* saving over a file when the disk has a little room, but not enough */
    check("write-file", ao_write_file("old.txt", "old text", 8) == 0 && ao_write_file("spare.dat", big, 3000) == 0);
    check("write-file-bad", ao_write_file("old.txt", (void*)0x1000, 8) == -1);
    fd = ao_open_mode("fill.dat", AO_O_APPEND);
    while (ao_fwrite(fd, big, sizeof(big)) == (int)sizeof(big)) {}
    ao_close(fd); ao_unlink("spare.dat");
    check("write-file-full", ao_write_file("old.txt", big, sizeof(big)) == -1);
    fd = ao_open("old.txt");
    check("old-file-kept", ao_read(fd, back, 100) == 8 && back[0] == 'o' && back[7] == 't');
    ao_close(fd); ao_unlink("fill.dat");
    check("write-file-again", ao_write_file("old.txt", big, sizeof(big)) == 0);
    fd = ao_open("old.txt");
    check("write-file-size", ao_seek(fd, 0, 2) == (int)sizeof(big));
    ao_close(fd); ao_unlink("old.txt");

    /* thirteen handles for one program, besides its input, output and errors */
    for (int i = 3; i < 64; i++) ao_close(i);
    ao_write_file("one.txt", "1", 1);
    int opened = 0, last = -1;
    while (opened < 20 && (fd = ao_open("one.txt")) >= 0) { last = fd; opened++; }
    check("thirteen-handles", opened == 13 && ao_open("one.txt") == -1);
    check("handle-again", ao_close(last) == 0 && ao_open("one.txt") >= 0);
    for (int i = 3; i < 64; i++) ao_close(i);
    ao_unlink("one.txt");

    /* a program in a folder with a space in its name, and arguments with spaces */
    fd = ao_open(ao_argv(0));
    n = ao_read(fd, back, sizeof(back));
    ao_close(fd);
    ok = ao_mkdir("my docs") == 0 && ao_write_file("my docs/copy.aob", back, (uint32_t)n) == 0;
    int status = -1, pid = ao_spawn("\"my docs/copy.aob\" args \"one two\" \"\" \"last  one");
    check("quoted-path", ok && pid > 0 && ao_waitpid(pid, &status, 0) == pid && status == 0);
    check("no-name", ao_spawn("\"\" x") == -1 && ao_spawn(" ") == -1 && ao_spawn("my docs/copy.aob") == -1);
    ao_unlink("my docs/copy.aob"); ao_rmdir("my docs");

    /* the clipboard */
    check("clip-set", ao_clip_set("some text", 9) == 0 && ao_clip_get(0, 0) == 9);
    back[4] = '#';
    check("clip-part", ao_clip_get(back, 4) == 9 && back[0] == 's' && back[3] == 'e' && back[4] == '#');
    check("clip-bad", ao_clip_set("a\0b", 3) == -1 && ao_clip_set((const char*)0x1000, 5) == -1
        && ao_clip_set(big, 256 * 1024 + 1) == -1 && ao_clip_get((char*)0x1000, 5) == -1 && ao_clip_get(0, 0) == 9);
    check("clip-big", ao_clip_set(big, sizeof(big)) == 0 && ao_clip_get(back, sizeof(back)) == (int)sizeof(big)
        && back[0] == big[0] && back[sizeof(back) - 1] == big[sizeof(big) - 1]);
    check("clip-empty", ao_clip_set("", 0) == 0 && ao_clip_get(back, 5) == 0);

    /* heap */
    char* base = ao_sbrk(0);
    char* old = ao_sbrk(10000);
    check("sbrk-grow", base != (char*)-1 && old == base);
    base[0] = 1; base[9999] = 2;
    check("sbrk-use", ao_sbrk(0) == base + 10000 && base[0] == 1 && base[9999] == 2);
    ao_sbrk(-10000);
    ao_sbrk(10000);
    check("sbrk-cleared", base[0] == 0 && base[9999] == 0);
    check("sbrk-limit", ao_sbrk(0x50000000) == (void*)-1 && ao_sbrk(-0x20000) == (void*)-1);
    for (int round = 0; round < 3; round++) {
        check("sbrk-1mb", ao_sbrk(1000000) != (void*)-1);
        base[999999 + 10000] = 5;
        ao_sbrk(-1000000);
    }
    check("sbrk-shrunk", ao_sbrk(0) == base + 10000);
    ao_print("files done, failures: ");
    ao_putchar((char)('0' + failures));
    ao_putchar('\n');
    ao_exit(0);
}
