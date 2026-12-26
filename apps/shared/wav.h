/* Sound files (.wav): what is in them, and their sound as the computer plays it, 48000 frames of two numbers a second. */
#ifndef WAV_H
#define WAV_H

#define WAV_OUT 48000

typedef struct {
    int rate, channels, bytes;          /* bytes: of one number, 1 to 4 */
    unsigned start, length;             /* of the sound in the file */
    /* where wav_convert is: between two frames, so many parts of WAV_OUT behind the first */
    int before[2], after[2];
    int part, began;
} wav_t;

static unsigned wav_number(const unsigned char* p, int bytes) {
    unsigned n = 0;
    for (int i = 0; i < bytes; i++) n |= (unsigned)p[i] << 8 * i;
    return n;
}

static int wav_is(const unsigned char* p, const char* name) { return p[0] == name[0] && p[1] == name[1] && p[2] == name[2] && p[3] == name[3]; }

/* p: the beginning of the file, n bytes. 0, or -1 if it is no sound that is simply numbers. */
static int wav_open(wav_t* w, const unsigned char* p, unsigned n) {
    *w = (wav_t){ 0 };
    if (n < 12 || !wav_is(p, "RIFF") || !wav_is(p + 8, "WAVE")) return -1;
    for (unsigned at = 12; n - at >= 8; ) {
        unsigned size = wav_number(p + at + 4, 4);
        const unsigned char* c = p + at + 8;
        if (wav_is(p + at, "data")) {
            w->start = at + 8;
            w->length = size;
            return w->bytes ? 0 : -1;
        }
        if (size >= n - at - 8) return -1;
        if (wav_is(p + at, "fmt ") && size >= 16) {
            unsigned kind = wav_number(c, 2), bits = wav_number(c + 14, 2);
            if (kind == 0xFFFE && size >= 26) kind = wav_number(c + 24, 2);
            w->channels = (int)wav_number(c + 2, 2);
            w->rate = (int)wav_number(c + 4, 4);
            if (kind != 1 || w->channels < 1 || w->channels > 8 || w->rate < 1000 || w->rate > 384000 || bits < 8 || bits > 32 || bits % 8) return -1;
            w->bytes = (int)bits / 8;
        }
        at += 8 + size;
        if (size % 2 && at < n) at++;
    }
    return -1;
}

static int wav_frame(const wav_t* w) { return w->channels * w->bytes; }

/* The two highest bytes; a single one has no sign. */
static int wav_sample(const wav_t* w, const unsigned char* p) {
    return w->bytes == 1 ? (*p - 128) * 256 : (short)wav_number(p + w->bytes - 2, 2);
}

/* Makes at most room frames out of the whole frames in the n bytes at p. *used: how many bytes are done with. */
static int wav_convert(wav_t* w, const unsigned char* p, int n, int* used, short* out, int room) {
    int size = wav_frame(w), at = 0, made = 0;
    for (;;) {
        while (!w->began || w->part >= WAV_OUT) {
            if (n - at < size) { *used = at; return made; }
            for (int side = 0; side < 2; side++) {
                w->before[side] = w->after[side];
                w->after[side] = wav_sample(w, p + at + (side && w->channels > 1 ? w->bytes : 0));
            }
            at += size;
            if (w->began) w->part -= WAV_OUT;
            w->began = 1;
        }
        if (made == room) { *used = at; return made; }
        for (int side = 0; side < 2; side++)
            out[made * 2 + side] = (short)(w->before[side] + (long long)(w->after[side] - w->before[side]) * w->part / WAV_OUT);
        made++;
        w->part += w->rate;
    }
}

#endif
