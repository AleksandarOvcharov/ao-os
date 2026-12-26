/* files.aob: the desktop's file manager. Double click or Enter: open. Backspace: the folder above.
 * N: new folder. E: rename. D or Delete: delete (asks first). R: read the folder again.
 * Ctrl+C, Ctrl+X, Ctrl+V: copy a file or folder, cut it, put it into the folder shown. */
#include "files.h"
#include "aob.h"

#define MAX_FILES 512
#define TOP 58                      /* the buttons and the folder's name */

static ao_dirent_t files[MAX_FILES];
char cwd[256];
static uint32_t disk_kb, free_kb;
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
    list.h = ui_h - TOP - 26;
    ao_fill_rect(0, 0, ui_w, TOP, UI_FACE);
    ao_fill_rect(0, TOP, 6, ui_h - TOP, UI_FACE);
    ao_fill_rect(ui_w - 6, TOP, 6, ui_h - TOP, UI_FACE);
    ao_fill_rect(0, ui_h - 26, ui_w, 26, UI_FACE);
    for (int i = 0; i < nbuttons; i++) ui_draw_button(&buttons[i]);
    ui_text(8, 36, cwd, (ui_w - 16) / 8, UI_TEXT, UI_FACE);
    ui_draw_list(&list);
    char state[64];
    ao_itoa(list.count, state);
    ao_strcpy(state + ao_strlen(state), list.count == 1 ? " item, " : " items, ");
    if (disk_kb) {
        int big = free_kb >= 10240;
        ao_itoa((int)(big ? free_kb / 1024 : free_kb), state + ao_strlen(state));
        ao_strcpy(state + ao_strlen(state), big ? " MB free" : " KB free");
    } else ao_strcpy(state + ao_strlen(state), "kept in memory until the computer is turned off");
    ui_text(8, ui_h - 21, state, (ui_w - 16) / 8, UI_TEXT, UI_FACE);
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
    ao_disk(&disk_kb, &free_kb);
    ui_list_clamp(&list);
}

static void go(const char* folder) {
    if (ao_chdir(folder) != 0) { ui_message("This folder cannot be opened.", "OK"); return; }
    list.at = list.top = list.clicked = 0;
    load();
}

/* Programs that ended are cleared away at once, so they do not hold a place among the processes. */
static void on_child(int sig) { (void)sig; while (ao_waitpid(-1, 0, 1) > 0) {} }

/* The chosen file's whole path into path[256]. 0: too long. */
static int whole_path(char* path) {
    if (join(path, cwd, files[list.at].name)) return 1;
    ui_message("The path is too long.", "OK");
    return 0;
}

/* cmd and the chosen file's whole path, in quotes: it may have spaces. */
static void start(const char* cmd) {
    char path[256], line[300];
    if (!whole_path(path)) return;
    ao_strcpy(line, cmd);
    ao_strcpy(line + ao_strlen(line), "\"");
    ao_strcpy(line + ao_strlen(line), path);
    ao_strcpy(line + ao_strlen(line), "\"");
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
    if (ends(name, ".bmp")) { start("/bin/paint.aob "); return; }
    if (ends(name, ".csv")) { start("/bin/sheet.aob "); return; }
    if (ends(name, ".wav")) { start("/bin/play.aob "); return; }
    if (!ends(name, ".aob")) { start("/bin/notepad.aob "); return; }

    aob_header_t h;
    int fd = ao_open(name), n = ao_read(fd, (char*)&h, sizeof h);
    ao_close(fd);
    if (n != (int)sizeof h || h.magic != AOB_MAGIC) ui_message("This is not a program.", "OK");
    else if (!(h.flags & AOB_FLAG_WINDOW)) ui_message("This program works in the terminal:\ntype its name there.", "OK");
    else start("");
}

static void delete_chosen(void) {
    char text[300] = "Delete ", path[256];
    if (!list.count) return;
    ao_strcpy(text + 7, files[list.at].name);
    ao_strcpy(text + ao_strlen(text), files[list.at].is_dir ? "\nand everything in it?" : "?");
    if (ui_message(text, "Yes|No") != 0) return;
    if (files[list.at].is_dir) {
        int bad = !whole_path(path) || delete_tree(path, 0) != 0;
        ao_chdir(cwd);
        if (bad) ui_message("Not everything could be deleted.", "OK");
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
    if (!list.count || !whole_path(path)) return;
    ao_clip_set(path, (uint32_t)ao_strlen(path));
    ao_strcpy(cut, and_cut ? path : "");
}

static void paste(void) {
    char path[256], name[256], to[256];
    int n = ao_clip_get(path, sizeof path - 1), slash = 0;      /* the size of all, which may be more */
    path[n < 0 || n >= (int)sizeof path ? 0 : n] = '\0';
    if (path[0] != '/' || !path[1] || !is_there(path)) { ui_message("Choose a file or folder and press Copy first.", "OK"); return; }
    int folder = is_folder(path);
    for (int i = 0; path[i]; i++) if (path[i] == '/') slash = i;
    ao_strcpy(name, path + slash + 1);
    for (int i = 0; folder && i <= n; i++) {                /* the folder shown is path or in it */
        char a = i == n ? '/' : path[i], b = cwd[i] ? cwd[i] : '/';
        if ((a | 32) != (b | 32)) break;
        if (i == n) { ui_message("A folder cannot be copied into itself.", "OK"); return; }
    }
    while (is_there(name)) if (!ui_ask("There is something with this name.\nName of the copy:", name, sizeof name)) return;
    int bad = !join(to, cwd, name) || (folder ? copy_tree(path, to, 0) : copy_file(path, to)) != 0;
    ao_chdir(cwd);
    if (bad) ui_message(folder ? "Not everything could be copied.\nThe disk may be full." : "It could not be copied.\nThe disk may be full.", "OK");
    else if (ao_strcmp(cut, path) == 0) {
        if ((folder ? delete_tree(path, 0) : ao_unlink(path)) != 0) ui_message("It is copied, but the first one could not be deleted.", "OK");
        ao_chdir(cwd);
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

AO_NEEDS(AO_READ | AO_WRITE | AO_START | AO_NET);      /* the last one for the browser, which it can start */

void _start(void) {
    static char labels[] = "Up|New folder|Rename|Copy|Paste|Delete|Refresh";
    if (ui_open("Files", 540, 380, draw) != 0) ao_exit(1);
    ao_signal(SIGCHLD, on_child);
    nbuttons = ui_row(buttons, 7, 6, 6, labels);
    if (ao_argc() > 1) ao_chdir(ao_argv(1));
    load();

    for (;;) {
        draw();
        ui_event_t e;
        ui_wait(&e);
        if (e.type == UI_CLOSE) break;
        int key = e.type == UI_KEY ? cp1251_latin(e.key) : 0, button = -1;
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
