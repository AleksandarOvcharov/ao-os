/* Pictures from .bmp files and into them */
#include "paint.h"
#include "bmp.h"

static uint8_t buffer[65536];

/* Reads until the buffer has n bytes or the file ends. */
static int read_all(int fd, uint8_t* out, int n) {
    int got = 0, r;
    while (got < n && (r = ao_read(fd, (char*)out + got, (uint32_t)(n - got))) > 0) got += r;
    return got;
}

void open_picture(const char* file) {
    static bmp_t b;
    int fd = ao_open(file);
    if (fd < 0) { ui_message("There is no such file.", "OK"); return; }
    int n = read_all(fd, buffer, BMP_START);
    if (bmp_read(&b, buffer, n, MAX_W, MAX_H) != 0) ui_message("This is not a picture that paint can read.\nIt opens .bmp files.", "OK");
    else if (resize(b.w, b.h) != 0) ui_message("The picture is too big for the memory.", "OK");
    else {
        clear();
        ao_seek(fd, (long)b.data, 0);
        int fits = (int)(sizeof buffer / b.row), missing = 0;
        for (int y = 0; y < h && !missing; y += fits) {
            int rows = h - y < fits ? h - y : fits, got = read_all(fd, buffer, rows * (int)b.row) / (int)b.row;
            for (int i = 0; i < got; i++) bmp_unpack(&b, buffer + (uint32_t)i * b.row, at(0, b.from_top ? y + i : h - 1 - y - i));
            missing = got < rows;
        }
        if (file != name) ao_strcpy(name, file);
        dirty = 0;
        if (missing) ui_message("The end of the picture is missing.", "OK");
    }
    ao_close(fd);
}

int write_picture(const char* file) {
    uint32_t row = (uint32_t)(w * 3 + 3) / 4 * 4;
    int fits = (int)(sizeof buffer / row), ok = 1;
    bmp_write_head(buffer, w, h);
    if (ao_write_file(file, buffer, BMP_HEAD) != 0) return -1;
    int fd = ao_open_mode(file, AO_O_APPEND);
    if (fd < 0) return -1;
    for (int y = h; y > 0 && ok; ) {
        int n = 0;
        while (n < fits && y > 0) {
            uint8_t* out = buffer + (uint32_t)n++ * row;
            ao_memcpy(out, at(0, --y), (size_t)w * 3);
            for (uint32_t i = (uint32_t)w * 3; i < row; i++) out[i] = 0;
        }
        ok = ao_fwrite(fd, (const char*)buffer, (uint32_t)n * row) == n * (int)row;
    }
    ao_close(fd);
    return ok ? 0 : -1;
}
