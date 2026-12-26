/* play.aob file.wav ...: plays sound files. Ctrl+C ends it.
 * shortcut: .wav only; add MP3 or FLAC when somebody has them on AO OS. */
#include "ao.h"
#include "shared/wav.h"

#define AT_ONCE 1024

static unsigned char data[65536];       /* the first ones must hold everything that comes before the sound */
static short sound[AT_ONCE * 2];

static void two(int n) { ao_putchar((char)('0' + n / 10 % 10)); ao_putchar((char)('0' + n % 10)); }

static void number(int n) { char text[16]; ao_itoa(n, text); ao_print(text); }

static int play(const char* name) {
    wav_t w;
    int fd = ao_open(name), have = fd < 0 ? -1 : ao_read(fd, (char*)data, sizeof data);
    ao_print(name);
    if (have < 0) { ao_println(": cannot be read"); return 1; }
    if (wav_open(&w, data, (unsigned)have) != 0) { ao_println(": not a .wav file with plain (PCM) sound"); ao_close(fd); return 1; }
    int size = wav_frame(&w), end = ao_seek(fd, 0, 2);
    unsigned left = (unsigned)end - w.start < w.length ? (unsigned)end - w.start : w.length;      /* some are cut off, or do not know their length */
    int seconds = (int)(left / (unsigned)size / (unsigned)w.rate);
    ao_print(": "); number(seconds / 60); ao_putchar(':'); two(seconds % 60);
    ao_print(", "); number(w.rate); ao_print(" Hz, "); number(w.bytes * 8); ao_println(w.channels == 1 ? " bits, mono" : " bits, stereo");

    ao_seek(fd, (long)w.start, 0);
    int kept = 0;                       /* the beginning of a frame */
    while (left) {
        unsigned most = sizeof data - (unsigned)kept;
        int n = ao_read(fd, (char*)data + kept, left < most ? left : most), at = 0, used, made;
        if (n <= 0) break;
        left -= (unsigned)n;
        n += kept;
        do {
            made = wav_convert(&w, data + at, n - at, &used, sound, AT_ONCE);
            at += used;
            if (made && ao_sound(sound, (uint32_t)made) < made) { ao_close(fd); return 1; }
        } while (made == AT_ONCE);
        kept = n - at;
        for (int i = 0; i < kept; i++) data[i] = data[at + i];
    }
    ao_close(fd);
    return 0;
}

AO_NEEDS(AO_READ);

void _start(void) {
    int bad = 0;
    if (ao_argc() < 2) { ao_println("Usage: play file.wav ..."); ao_exit(1); }
    if (ao_volume(-1) < 0) { ao_println("This computer has no sound that AO OS can use"); ao_exit(1); }
    for (int i = 1; i < ao_argc(); i++) bad |= play(ao_argv(i));
    ao_sound_wait();
    ao_exit(bad);
}
