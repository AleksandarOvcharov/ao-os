/* The file commands of the shell (mv, tree) on a real FAT image: the commands
 * call the fs_* interface, which here goes straight to the FAT driver. */
#define main fat_test_main
#include "fat_host_test.c"
#undef main

#include "../../kernel/shell/commands/fs/copy.c"
#include "../../kernel/shell/commands/fs/dirs.c"

/* The terminal: collect what is written. */
static char screen[8192];
static size_t screen_len;
void terminal_putchar(char c) { if (screen_len < sizeof(screen) - 1) screen[screen_len++] = c; screen[screen_len] = 0; }
void terminal_writestring(const char* s) { while (*s) terminal_putchar(*s++); }
void terminal_setcolor(uint8_t color) { (void)color; }
uint8_t vga_entry_color(enum vga_color fg, enum vga_color bg) { return (uint8_t)(fg | bg << 4); }
int fs_rmdir(const char* n) { return fat_rmdir(n); }
void print_uint32(uint32_t v) { char t[16]; snprintf(t, sizeof(t), "%u", v); terminal_writestring(t); }
int shell_is_builtin(const char* name) { (void)name; return 0; }
int is_system_file(const char* name) { return strcmp(name, "kept.aob") == 0; }
int aob_find(const char* name, char* path) { (void)name; (void)path; return -1; }

int fs_create(const char* n, const char* d, uint32_t s) { return fat_create(n, d, s); }
int fs_read(const char* n, char* b, uint32_t* s, uint32_t m) { return fat_read(n, b, s, m); }
int fs_read_at(const char* n, uint32_t o, char* b, uint32_t l) { return fat_read_at(n, o, b, l); }
int fs_write_at(const char* n, uint32_t o, const char* d, uint32_t l) { return fat_write_at(n, o, d, l); }
void terminal_write(const char* s, size_t n) { while (n--) terminal_putchar(*s++); }
int fs_delete(const char* n) { return fat_delete(n); }
int fs_mkdir(const char* n) { return fat_mkdir(n); }
int fs_chdir(const char* n) { return fat_chdir(n); }
const char* fs_getcwd(void) { return fat_getcwd(); }
process_t* process_get_current(void) { static process_t p = { .home = FS_HOME }; return &p; }
int fs_list(fs_file_info_t** f, int* c) { void* e; int r = fat_list(&e, c); *f = e; return r; }

static const char* find(const char* from, const char* text) {
    size_t n = strlen(text);
    for (; *from; from++) if (strncmp(from, text, n) == 0) return from;
    return 0;
}
static int has(const char* text) { return find(screen, text) != 0; }
static void clear_screen(void) { screen_len = 0; screen[0] = 0; }

int main(int argc, char** argv) {
    if (argc != 2) { fprintf(stderr, "usage: %s IMAGE\n", argv[0]); return 2; }
    disk = fopen(argv[1], "r+b"); CHECK(disk);
    CHECK(host_seek(disk, 0, SEEK_END) == 0); disk_sectors = (uint64_t)host_tell(disk) / 512;
    block_cache_init(); fat_init(); CHECK(fat_available());
    char out[16]; uint32_t got;

    /* mv: the same file under another spelling must survive. */
    CHECK(fat_create("a.txt", "DATA", 4) == 0);
    cmd_mv("a.txt A.TXT");
    CHECK(fat_read("A.TXT", out, &got, sizeof(out)) == 0 && got == 4 && memcmp(out, "DATA", 4) == 0);
    cmd_mv("A.TXT A.TXT");
    CHECK(fat_read("a.txt", out, &got, sizeof(out)) == 0 && got == 4);
    cmd_mv("a.txt b.txt");                              /* an ordinary move */
    CHECK(fat_read("b.txt", out, &got, sizeof(out)) == 0 && got == 4);
    CHECK(fat_read("a.txt", out, &got, sizeof(out)) != 0);
    CHECK(fat_create("kept.aob", "SYS", 3) == 0);         /* the system's: neither moved nor written over */
    cmd_mv("kept.aob c.txt"); cmd_cp("b.txt kept.aob");
    CHECK(fat_read("kept.aob", out, &got, sizeof(out)) == 0 && got == 3 && fat_read("c.txt", out, &got, sizeof(out)) != 0);
    cmd_mv("missing.txt c.txt");
    CHECK(fat_read("c.txt", out, &got, sizeof(out)) != 0);

    /* A file bigger than the shell's buffer: copy and move in pieces. */
    {
        uint32_t big = FS_MAX_FILESIZE * 2 + 777;
        char* data = malloc(big), * back = malloc(big);
        CHECK(data && back);
        for (uint32_t i = 0; i < big; i++) data[i] = (char)(i * 31 + (i >> 9));
        CHECK(fat_create("big.dat", data, big) == 0);
        cmd_cp("big.dat copy.dat");
        got = 0; CHECK(fat_read("copy.dat", back, &got, big) == 0 && got == big && memcmp(back, data, big) == 0);
        cmd_cp("big.dat copy.dat");                         /* refused: it exists, and it stays whole */
        got = 0; CHECK(fat_read("copy.dat", back, &got, big) == 0 && got == big);
        cmd_mv("big.dat BIG.DAT");                          /* the same file: untouched */
        got = 0; CHECK(fat_read("big.dat", back, &got, big) == 0 && got == big && memcmp(back, data, big) == 0);
        cmd_mv("copy.dat moved.dat");
        got = 0; CHECK(fat_read("moved.dat", back, &got, big) == 0 && got == big && memcmp(back, data, big) == 0);
        CHECK(fat_read("copy.dat", back, &got, big) != 0);
        clear_screen(); cmd_cp("none.dat x.dat"); CHECK(has("Source not found: none.dat"));
        CHECK(fat_delete("big.dat") == 0 && fat_delete("moved.dat") == 0);
        free(data); free(back);
    }

    /* tree: shows the subdirectory once and leaves the current directory alone. */
    CHECK(fat_mkdir("sub") == 0); CHECK(fat_chdir("sub") == 0);
    CHECK(fat_create("in.txt", "x", 1) == 0); CHECK(fat_chdir("..") == 0);
    CHECK(fat_create("Z.txt", "z", 1) == 0);
    clear_screen();
    cmd_tree();
    CHECK(strcmp(fat_getcwd(), "/") == 0);
    CHECK(has("in.txt") && has("Z.txt") && has("[Sub]") == 0 && has("[sub]"));
    CHECK(!has("[.]") && !has("[..]"));                 /* no dot entries */
    CHECK(find(find(screen, "[sub]") + 1, "[sub]") == 0);

    printf("PASS shell files\n");
    fclose(disk);
    return 0;
}
