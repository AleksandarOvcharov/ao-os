/* Host test: finding the outputs of a sound chip (codec.c) and mixing (sound.c), without a controller. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "sound.h"
#include "../../kernel/drivers/sound/hda.h"

static int checks, failed;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failed++; } } while (0)

void klog_info(const char* m) { (void)m; }
uint64_t arch_irq_save(void) { return 0; }
void arch_irq_restore(uint64_t f) { (void)f; }
static uint32_t ticks = 1;
uint32_t timer_get_ticks(void) { return ticks; }

/* ── A chip as laptops have it ── */
typedef struct { uint32_t kind, pin, purpose, in, out, length, list[2]; } node_t;
static const node_t nodes[] = {
    [2] = { .kind = 0x0041D, .out = 0x57 }, [3] = { .kind = 0x0041D, .out = 0x57 },                             /* converters; bit 10: power */
    [6] = { .kind = 0x00211 },                                                                                  /* a digital one */
    [0x0B] = { .kind = 0x20010B, .in = 0x17, .length = 2, .list = { 0x1918 } },                                /* what the microphones bring */
    [0x0C] = { .kind = 0x20010B, .in = 0x80000000, .length = 2, .list = { 0x0B02 } },
    [0x0D] = { .kind = 0x20010B, .in = 0x80000000, .length = 2, .list = { 0x030B } },                          /* its converter comes second */
    [0x14] = { .kind = 0x40058D, .pin = 0x10014, .purpose = 0x90170110, .out = 0, .length = 1, .list = { 0x0C } },      /* speaker with an amplifier */
    [0x18] = { .kind = 0x40058D, .pin = 0x3734, .purpose = 0x04A11020, .length = 1, .list = { 0x0C } },        /* microphone */
    [0x19] = { .kind = 0x40048B, .pin = 0x24, .purpose = 0x90A60130 },
    [0x1A] = { .kind = 0x40058D, .pin = 0x3734, .purpose = 0x411111F0, .length = 1, .list = { 0x0C } },        /* connected to nothing */
    [0x1E] = { .kind = 0x400781, .pin = 0x14, .purpose = 0x01451130, .length = 1, .list = { 0x06 } },          /* digital */
    [0x21] = { .kind = 0x40058D, .pin = 0x1001C, .purpose = 0x04211010, .out = 0, .length = 2, .list = { 0x8D0C } },     /* headphones: 0x0C up to 0x0D */
};
#define NODES (int)(sizeof nodes / sizeof nodes[0])
static uint32_t set[NODES][16], volume_in[NODES][16], volume_out[NODES], stream[NODES], format[NODES];
static int wide, dead, headphones, circles, asked;

uint32_t hda_command(int codec, int node, uint32_t verb) {
    static const node_t none;
    const node_t* n = node < NODES ? &nodes[node] : &none;
    uint32_t v = verb >> 8, p = verb & 0xFF;
    asked++;
    if (codec != 2 || dead) return 0xFFFFFFFF;
    if (circles && verb == 0xF0009 && node > 1) return node > 0x18 ? 0x40010D : 0x20010B;
    if (circles && verb == 0xF000E) return 8;
    if (circles && v == 0xF02) return 0x8308 + (p << 24 | 0x100000);
    if (circles && verb == 0xF000C) return 0x10;
    if (circles && v == 0xF1C) return 0;
    if (verb >> 16 == 2) { format[node] = verb & 0xFFFF; return 0; }
    if (verb >> 16 == 3) {
        if (verb & 0x8000) volume_out[node] = verb & 0xFF;
        if (verb & 0x4000) volume_in[node][verb >> 8 & 15] = (verb & 0xFF) | 0x100;
        return 0;
    }
    if (v >> 4 == 0x70) { set[node][v & 15] = p | 0x100; return 0; }
    if (v == 0xF09) return node == 0x21 && headphones ? 0x80000000u : 0;
    if (v == 0xF1C) return n->purpose;
    if (v == 0xF02) return wide ? ((n->list[0] >> (p * 8) & 0x80) << 8 | (n->list[0] >> (p * 8) & 0x7F)) | (n->list[0] >> (p * 8 + 8) & 0x80) << 24 | (n->list[0] >> (p * 8 + 8) & 0x7F) << 16 : n->list[p / 4];
    if (v != 0xF00) return 0;
    if (p == 4) return node == 0 ? 0x00010001 : node == 1 ? 0x00020023 : 0;
    if (p == 5) return 1;
    if (p == 9) return node < NODES && n->kind ? n->kind : 0xF00000;
    if (p == 0x0C) return n->pin;
    if (p == 0x0D) return node == 1 ? 0x80051F03 : n->in;
    if (p == 0x0E) return n->length | (wide ? 0x80 : 0);
    if (p == 0x12) return node == 1 ? 0x80051F05 : n->out;
    return 0;
}

static void codec_checks(void) {
    for (wide = 0; wide < 2; wide++) {
        memset(set, 0, sizeof set); memset(volume_in, 0, sizeof volume_in); memset(stream, 0, sizeof stream); memset(format, 0, sizeof format);
        headphones = 0;
        CHECK(codec_start(0) == -1 && codec_start(2) == 0);
        CHECK(set[1][5] == 0x100);                                                              /* everything is switched on */
        CHECK(set[2][6] == 0x110 && format[2] == HDA_FORMAT && set[2][5] == 0x100 && volume_out[2] == 0x57);
        CHECK(!set[6][6] && !set[3][6]);                                                        /* the digital one, and one that nobody needs */
        CHECK(volume_in[0x0C][0] == 0x100 && volume_in[0x0C][1] == 0x180);                      /* the microphone is not heard */
        CHECK(set[0x14][7] == 0x140 && set[0x14][12] == 0x102 && volume_out[0x14] == 0);
        CHECK(set[0x21][7] == 0x1C0 && set[0x21][1] == 0x100);                                  /* the first of two */
        CHECK(!set[0x18][7] && !set[0x1A][7] && !set[0x1E][7]);
        headphones = 1; codec_check(); CHECK(set[0x14][7] == 0x100 && set[0x21][7] == 0x1C0);
        headphones = 0; codec_check(); CHECK(set[0x14][7] == 0x140);
        headphones = 1; codec_start(2); CHECK(set[0x14][7] == 0x100);                           /* plugged in from the start */
    }
    circles = 1; asked = 0; CHECK(codec_start(2) == -1 && asked < 200000); circles = 0;
    dead = 1; CHECK(codec_start(2) == -1);
}

/* ── A controller that plays when it is told to ── */
static int16_t ring[SOUND_FRAMES * 2];
static uint32_t position;
static int on, starts;
int hda_start(void) { return 0; }
int16_t* hda_ring(void) { return ring; }
uint32_t hda_position(void) { return position; }
static void take(uint32_t frames);
void hda_run(int now) { on = now; if (now) { position = 0; starts++; take(2048); } }

static int16_t heard[2000000];
static uint32_t nheard;
static void take(uint32_t frames) { for (; frames; frames--, position = (position + 1) % SOUND_FRAMES) heard[nheard++] = ring[position * 2]; }
static void pass(uint32_t frames) {                             /* a hundredth of a second or so */
    if (on) take(frames);
    ticks++;
    sound_tick();
}

static void mix_checks(void) {
    static int16_t a[48000 * 2], b[48000 * 2];
    for (int i = 0; i < 48000; i++) { a[i * 2] = a[i * 2 + 1] = (int16_t)(1000 + i % 7); b[i * 2] = b[i * 2 + 1] = 100; }
    CHECK(sound_init() == 0 && sound_ready() && sound_volume() == 70);
    sound_set_volume(100);
    CHECK(sound_heard(0) && !on);
    uint64_t at = 0, bt = 0;
    uint32_t done = sound_play(&at, a, 48000);
    CHECK(on && done == 12000 - 4096 && !sound_heard(at));                              /* not more than a quarter of a second */
    while (done < 48000) { pass(481); done += sound_play(&at, a + done * 2, 48000 - done); }
    do pass(479); while (on);
    uint32_t from = 0;
    while (from < nheard && !heard[from]) from++;
    int same = 1;
    for (uint32_t i = 0; i < 48000; i++) same &= heard[from + i] == a[i * 2];
    CHECK(from > 2048 && from < 6000 && same && nheard > from + 48000 && heard[from + 48000] == 0 && sound_heard(at));       /* all of it, without a gap, once */

    nheard = 0; done = 0;                                       /* again, with another program in between */
    uint32_t other = 0;
    for (int i = 0; i < 200; i++) {
        if (done < 48000) done += sound_play(&at, a + done * 2, 48000 - done);
        if (i > 30 && other < 9600) other += sound_play(&bt, b + other * 2, 9600 - other);
        pass(480);
    }
    int with = 0, alone = 0;
    for (uint32_t i = 0; i < nheard; i++) { with += heard[i] >= 1100; alone += heard[i] >= 1000 && heard[i] < 1010; }
    CHECK(!on && starts == 2 && done == 48000 && other == 9600 && with == 9600 && alone == 48000 - 9600);

    nheard = 0;                                                 /* too loud together, and half the volume */
    for (int i = 0; i < 96000; i++) a[i] = 30000;
    at = bt = 0;
    sound_play(&at, a, 4800); sound_play(&bt, a, 4800);
    pass(480); do pass(480); while (on);
    int most = 0; for (uint32_t i = 0; i < nheard; i++) if (heard[i] > most) most = heard[i];
    CHECK(most == 32767);
    nheard = 0; sound_set_volume(50); at = 0; sound_play(&at, a, 4800);
    pass(480); do pass(480); while (on);
    most = 0; for (uint32_t i = 0; i < nheard; i++) if (heard[i] > most) most = heard[i];
    CHECK(most == 7500);
    sound_set_volume(400); CHECK(sound_volume() == 100); sound_set_volume(-5); CHECK(sound_volume() == 0);
    sound_mute(); CHECK(sound_volume() == 50); sound_set_volume(30); sound_mute(); CHECK(sound_volume() == 0); sound_mute(); CHECK(sound_volume() == 30);
}

int main(void) {
    codec_checks();
    mix_checks();
    if (failed) return 1;
    printf("PASS sound (%d checks)\n", checks);
    return 0;
}
