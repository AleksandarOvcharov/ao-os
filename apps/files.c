/* files.aob: the desktop's file manager. Double click or Enter: open. Backspace: the folder above.
 * N: new folder. E: rename. D or Delete: delete (asks first). R: read the folder again.
 * Ctrl+C, Ctrl+X, Ctrl+V: copy a file, cut it, put it into the folder shown. */
#include "aoui.h"
#include "aob.h"

#define MAX_FILES 512
#define TOP 58                      /* the buttons and the folder's name */

static ao_dirent_t files[MAX_FILES];
static char cwd[256];
static char cut[256];                       /* the file that Paste moves and not only copies */
static ui_button_t buttons[7];
static int nbuttons;

static void row(int i, char* out) {
    char size[12];
    int name_w = (ui_w - 16 - UI_BAR) / 8 - 12, n = 0;
    if (name_w > 200) name_w = 200;
    for (const char* p = files[i].name; *p && n < name_w; p++) out[n++] = *p;
    while (n < name_w) out[n++] = ' ';
    if (files[i].is_dir) ao_strcpy(size, "<folder>");
    else ao_itoa((int)files[i].size, size);
    for (int k = (int)ao_strlen(size); k < 10; k++) out[n++] = ' ';
    ao_strcpy(out + n, size);
}

static ui_list_t list = { .text = row };

static void draw(void) {
    list.x = 6;
    list.y = TOP;
    list.w = ui_w - 12;
    list.h = ui_h - TOP - 6;
    ao_fill_rect(0, 0, ui_w, TOP, UI_FACE);
    ao_fill_rect(0, TOP, 6, ui_h - TOP, UI_FACE);
    ao_fill_rect(ui_w - 6, TOP, 6, ui_h - TOP, UI_FACE);
    ao_fill_rect(0, ui_h - 6, ui_w, 6, UI_FACE);
    for (int i = 0; i < nbuttons; i++) ui_draw_button(&buttons[i]);
    ui_text(8, 36, cwd, (ui_w - 16) / 8, UI_TEXT, UI_FACE);
    ui_draw_list(&list);
}

/* Folders first, then by name. */
static int before(const ao_dirent_t* a, const ao_dirent_t* b) {
    if (a->is_dir != b->is_dir) return a->is_dir > b->is_dir;
    return ao_strcmp(a->name, b->name) < 0;
}

static void load(void) {
    int n;
    list.count = 0;
    while (list.count < MAX_FILES
        && (n = ao_readdir_n((uint32_t)list.count, files + list.count, MAX_FILES - list.count < 64 ? MAX_FILES - list.count : 64)) > 0)
        list.count += n;
    for (int i = 1; i < list.count; i++) {
        ao_dirent_t f = files[i];
        int j = i;
        for (; j > 0 && before(&f, &files[j - 1]); j--) files[j] = files[j - 1];
        files[j] = f;
    }
    if (ao_getcwd(cwd, sizeof cwd) < 0) ao_strcpy(cwd, "?");
    ui_list_clamp(&list);
}

static void go(const char* folder) {
    if (ao_chdir(folder) != 0) { ui_message("This folder cannot be opened.", "OK"); return; }
    list.at = list.top = list.clicked = 0;
    load();
}

/* Programs that ended are cleared away at once, so they do not hold a place among the processes. */
static void on_child(int sig) { (void)sig; while (ao_waitpid(-1, 0, 1) > 0) {} }

/* cmd and the chosen file's whole path into line[256]. 0: too long. */
static int with_path(char* line, const char* cmd) {
    size_t n = ao_strlen(cmd), dir = ao_strlen(cwd), name = ao_strlen(files[list.at].name);
    if (n + dir + name + 2 > 256) { ui_message("The path is too long.", "OK"); return 0; }
    ao_strcpy(line, cmd);
    ao_strcpy(line + n, cwd);
    n += dir;
    if (line[n - 1] != '/') line[n++] = '/';
    ao_strcpy(line + n, files[list.at].name);
    return 1;
}

static void start(const char* cmd) {
    char line[256];
    if (!with_path(line, cmd)) return;
    int pid = ao_spawn(line);
    if (pid < 0) ui_message("The program could not be started.", "OK");
    else if (!ui_windowed) ao_waitpid(pid, 0, 0);       /* it has the screen until it ends */
}

/* end: in small letters. */
static int ends(const char* name, const char* end) {
    size_t n = ao_strlen(name), k = ao_strlen(end);
    if (n <= k) return 0;
    for (size_t i = 0; i < k; i++) if ((name[n - k + i] | 32) != (end[i] | 32)) return 0;
    return 1;
}

static void open_chosen(void) {
    const char* name = files[list.at].name;
    if (files[list.at].is_dir) { go(name); return; }
    if (ends(name, ".bmp")) { start("/paint.aob "); return; }
    if (!ends(name, ".aob")) { start("/notepad.aob "); return; }

    aob_header_t h;
    int fd = ao_open(name), n = ao_read(fd, (char*)&h, sizeof h);
    ao_close(fd);
    if (n != (int)sizeof h || h.magic != AOB_MAGIC) ui_message("This is not a program.", "OK");
    else if (!(h.flags & AOB_FLAG_WINDOW)) ui_message("This program works in the terminal:\ntype its name there.", "OK");
    else start("");
}

static void delete_chosen(void) {
    char text[128] = "Delete ";
    if (!list.count) return;
    ao_strcpy(text + 7, files[list.at].name);
    ao_strcpy(text + ao_strlen(text), "?");
    if (ui_message(text, "Yes|No") != 0) return;
    if (files[list.at].is_dir) {
        if (ao_rmdir(files[list.at].name) != 0) ui_message("The folder could not be deleted.\nIt must be empty.", "OK");
    } else if (ao_unlink(files[list.at].name) != 0) ui_message("It could not be deleted.", "OK");
    load();
}

static void choose(const char* name) {
    load();
    for (int i = 0; i < list.count; i++) if (ao_strcmp(files[i].name, name) == 0) list.at = i;
    ui_list_clamp(&list);
}

static void rename_chosen(void) {
    char name[256];
    if (!list.count) return;
    ao_strcpy(name, files[list.at].name);
    if (!ui_ask("New name:", name, sizeof name) || ao_strcmp(name, files[list.at].name) == 0) return;
    if (ao_rename(files[list.at].name, name) != 0) ui_message("It could not be renamed.\nThe name may be taken, or not allowed.", "OK");
    choose(name);
}

/* The path goes to the clipboard: another files window, or any program, can paste it. */
static void copy_chosen(int and_cut) {
    char path[256];
    if (!list.count || !with_path(path, "")) return;
    if (files[list.at].is_dir) { ui_message("Only files can be copied, not folders.", "OK"); return; }
    ao_clip_set(path, (uint32_t)ao_strlen(path));
    ao_strcpy(cut, and_cut ? path : "");
}

static int is_there(const char* name) {
    int fd = ao_open(name);
    if (fd >= 0) ao_close(fd);
    return fd >= 0;
}

/* 0, or -1 and no copy. */
static int copy_file(const char* from, const char* to) {
    static char part[65536];
    int in = ao_open(from), n = -1;
    if (in < 0) return -1;
    int out = ao_write_file(to, "", 0) == 0 ? ao_open_mode(to, AO_O_APPEND) : -1;
    if (out >= 0) {
        while ((n = ao_read(in, part, sizeof part)) > 0) if (ao_fwrite(out, part, (uint32_t)n) != n) { n = -1; break; }
        ao_close(out);
        if (n < 0) ao_unlink(to);
    }
    ao_close(in);
    return n;
}

static void paste(void) {
    char path[256], name[256];
    int n = ao_clip_get(path, sizeof path - 1), slash = 0;
    path[n < 0 ? 0 : n] = '\0';
    if (path[0] != '/' || !is_there(path)) { ui_message("Choose a file and press Copy first.", "OK"); return; }
    for (int i = 0; path[i]; i++) if (path[i] == '/') slash = i;
    ao_strcpy(name, path + slash + 1);
    while (is_there(name)) if (!ui_ask("There is a file with this name.\nName of the copy:", name, sizeof name)) return;
    if (copy_file(path, name) != 0) ui_message("It could not be copied.\nThe disk may be full.", "OK");
    else if (ao_strcmp(cut, path) == 0) {
        if (ao_unlink(path) != 0) ui_message("It is copied, but the first one could not be deleted.", "OK");
        cut[0] = '\0';
    }
    choose(name);
}

static void new_folder(void) {
    char name[32] = "";
    if (!ui_ask("Name of the new folder:", name, sizeof name)) return;
    if (ao_mkdir(name) != 0) ui_message("The folder could not be made.", "OK");
    load();
}

void _start(void) {
    static char labels[] = "Up|New folder|Rename|Copy|Paste|Delete|Refresh";
    if (ui_open("Files", 540, 360, draw) != 0) ao_exit(1);
    ao_signal(SIGCHLD, on_child);
    nbuttons = ui_row(buttons, 7, 6, 6, labels);
    load();

    for (;;) {
        draw();
        ui_event_t e;
        ui_wait(&e);
        if (e.type == UI_CLOSE) break;
        int key = e.type == UI_KEY ? e.key | 0x20 : 0, button = -1;
        for (int i = 0; i < nbuttons; i++) if (ui_clicked(&e, &buttons[i])) button = i;
        if (button == 0 || (e.type == UI_KEY && e.key == '\b')) go("..");
        else if (button == 1 || key == 'n') new_folder();
        else if (button == 2 || key == 'e') rename_chosen();
        else if (button == 3 || (e.type == UI_KEY && e.key == UI_CTRL('c'))) copy_chosen(0);
        else if (e.type == UI_KEY && e.key == UI_CTRL('x')) copy_chosen(1);
        else if (button == 4 || (e.type == UI_KEY && e.key == UI_CTRL('v'))) paste();
        else if (button == 5 || key == 'd' || (e.type == UI_KEY && e.key == AO_KEY_DELETE)) delete_chosen();
        else if (button == 6 || key == 'r') load();
        else if (ui_list_event(&list, &e)) open_chosen();
    }
    ao_exit(0);
}
