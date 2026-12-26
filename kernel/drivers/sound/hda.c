/* The controller for sound that computers have had on PCI since 2004. It takes the ring from memory by itself.
 * shortcut: the first one with an output that is not digital: no sound over HDMI, no recording, and nothing for
 * tablets and small laptops whose sound chip hangs on I2S; add those when a computer needs them. */
#include "hda.h"
#include "iommu.h"
#include "klog.h"
#include "pci.h"
#include "pmm.h"
#include "timer.h"

#define R_CAPS        0x00                      /* 16 bits: how many streams of which kind */
#define R_CONTROL     0x08
#define R_PRESENT     0x0E                      /* 16 bits: one for each codec that is there */
#define R_INTERRUPTS  0x20
#define R_COMMANDS    0x40                      /* the ring of commands: where, */
#define R_WRITTEN     0x48                      /* 16 bits: the last one that is there, */
#define R_TAKEN       0x4A                      /* and the last one that was taken */
#define R_COMMANDS_ON 0x4C                      /* 8 bits; the size two bytes further */
#define R_ANSWERS     0x50                      /* the same for the answers */
#define R_ANSWERED    0x58
#define R_EVERY       0x5A
#define R_ANSWERS_ON  0x5C
#define R_ANSWER_CAME 0x5D
#define R_STREAMS     0x80                      /* 0x20 bytes for each: first those that record, then those that play */
#define REGISTERS     0x4000

#define S_CONTROL     0x00
#define S_POSITION    0x04
#define S_LENGTH      0x08
#define S_LAST        0x0C                      /* 16 bits */
#define S_FORMAT      0x12                      /* 16 bits */
#define S_PIECES      0x18
#define S_RESET       1u
#define S_RUN         2u

#define RING_256      2                         /* so many commands and answers: the size that every controller has */
#define TIMEOUT_MS    20
#define PAGES         (1 + SOUND_BYTES / PAGE_SIZE)     /* commands, answers and pieces; then the sound */

typedef struct { uint64_t at; uint32_t bytes, interrupt; } piece_t;

static volatile uint8_t *base, *stream;
static uint32_t* commands;
static volatile uint32_t* answers;              /* two words for each: the answer, and from whom */
static int16_t* ring;
static uint64_t pieces;
static uint8_t at;                              /* the last command and the last answer */

static uint32_t rd(uint32_t r) { return *(volatile uint32_t*)(base + r); }
static uint16_t rd16(uint32_t r) { return *(volatile uint16_t*)(base + r); }
static void wr(uint32_t r, uint32_t v) { *(volatile uint32_t*)(base + r) = v; }
static void wr16(uint32_t r, uint16_t v) { *(volatile uint16_t*)(base + r) = v; }
static void wr64(uint32_t r, uint64_t v) { wr(r, (uint32_t)v); wr(r + 4, (uint32_t)(v >> 32)); }

/* All of them are read as 16 bits: QEMU knows each register only by its own address. */
static int wait_for(volatile uint8_t* r, uint16_t mask, uint16_t value, int ms) {
    stopwatch_t t = stopwatch_start();
    while ((*(volatile uint16_t*)r & mask) != value) if (stopwatch_ms(&t) > ms) return -1;
    return 0;
}
static int wait(volatile uint8_t* r, uint16_t mask, uint16_t value) { return wait_for(r, mask, value, TIMEOUT_MS); }

static void start_commands(uint64_t memory);

uint32_t hda_command(int codec, int node, uint32_t verb) {
    commands[++at] = (uint32_t)codec << 28 | (uint32_t)node << 20 | verb;
    asm volatile("" : : : "memory");
    wr16(R_WRITTEN, at);
    stopwatch_t t = stopwatch_start();
    while ((rd16(R_ANSWERED) & 0xFF) != at) {
        if (stopwatch_ms(&t) <= TIMEOUT_MS) continue;
        start_commands((uintptr_t)commands);    /* it has taken the command, so both rings begin anew */
        return 0xFFFFFFFF;
    }
    base[R_ANSWER_CAME] = 5;
    return answers[at * 2];
}

/* Both rings, empty. */
static void start_commands(uint64_t memory) {
    base[R_COMMANDS_ON] = 0;
    base[R_ANSWERS_ON] = 0;
    wait(base + R_COMMANDS_ON, 2, 0);
    wait(base + R_ANSWERS_ON, 2, 0);
    commands = (uint32_t*)(uintptr_t)memory;
    answers = (volatile uint32_t*)(uintptr_t)(memory + 2048);
    wr64(R_COMMANDS, (uintptr_t)commands);
    wr64(R_ANSWERS, (uintptr_t)answers);
    base[R_COMMANDS_ON + 2] = RING_256;
    base[R_ANSWERS_ON + 2] = RING_256;
    wr16(R_WRITTEN, 0);
    wr16(R_TAKEN, 0x8000);
    wait(base + R_TAKEN, 0x8000, 0x8000);       /* some never say it */
    wr16(R_TAKEN, 0);
    wait(base + R_TAKEN, 0x8000, 0);
    wr16(R_ANSWERED, 0x8000);
    wr16(R_EVERY, 1);
    at = 0;
    base[R_ANSWERS_ON] = 3;                     /* it says that an answer came, but R_INTERRUPTS keeps that from the processor */
    base[R_COMMANDS_ON] = 2;
}

static int start(const pci_device_t* dev) {
    if (ring || !(base = pci_registers(dev, REGISTERS)) || rd(R_CONTROL) == 0xFFFFFFFF) return -1;
    uint32_t caps = rd16(R_CAPS), record = caps >> 8 & 15;
    if (!(caps >> 12)) return -1;               /* none that only plays */
    stream = base + R_STREAMS + 0x20 * record;

    /* Memory is always read through the caches of the processor. */
    uint8_t express = pci_capability(dev, 0x10);
    if (express) pci_config_write32(dev, (uint8_t)(express + 8), pci_config_read32(dev->bus, dev->slot, dev->function, (uint8_t)(express + 8)) & 0xF7FF);
    if (dev->vendor_id == 0x8086) pci_config_write32(dev, 0x44, pci_config_read32(dev->bus, dev->slot, dev->function, 0x44) & ~7u);

    wr(R_CONTROL, 0);
    if (wait(base + R_CONTROL, 1, 0) != 0) return -1;
    timer_wait(1);
    wr(R_CONTROL, 1);
    if (wait(base + R_CONTROL, 1, 1) != 0) return -1;
    timer_wait(1);                              /* the codecs have half a millisecond to say that they are there */
    wr(R_INTERRUPTS, 0);

    uint64_t memory = dma_alloc(dev, PAGES);
    if (!memory) return -1;
    if ((memory + PAGES * PAGE_SIZE) >> 32 && !(caps & 1)) { dma_free(dev, memory, PAGES); return -1; }
    start_commands(memory);
    pieces = memory + 1024;
    piece_t* p = (piece_t*)(uintptr_t)pieces;   /* there must be two at least */
    for (int i = 0; i < 2; i++) p[i] = (piece_t){ memory + PAGE_SIZE + (uint64_t)i * SOUND_BYTES / 2, SOUND_BYTES / 2, 0 };

    uint32_t present = rd16(R_PRESENT);
    for (int codec = 0; codec < 15; codec++) {
        if (!(present >> codec & 1) || codec_start(codec) != 0) continue;
        ring = (int16_t*)(uintptr_t)(memory + PAGE_SIZE);
        return 0;
    }
    wr(R_CONTROL, 0);
    if (wait(base + R_CONTROL, 1, 0) == 0) dma_free(dev, memory, PAGES);
    return -1;
}

int hda_start(void) {
    static const pci_driver_t driver = { "hda", 0x040300, 0xFFFF00, start };
    return pci_start(&driver) ? 0 : -1;
}

int16_t* hda_ring(void) { return ring; }
uint32_t hda_position(void) { return *(volatile uint32_t*)(stream + S_POSITION) / 4 % SOUND_FRAMES; }

void hda_run(int on) {
    volatile uint32_t* control = (volatile uint32_t*)(stream + S_CONTROL);
    *control = 0;
    wait(stream + S_CONTROL, S_RUN, 0);
    if (!on) return;
    *control = S_RESET;
    wait_for(stream + S_CONTROL, S_RESET, S_RESET, 0);      /* QEMU never says it */
    *control = 0;
    wait(stream + S_CONTROL, S_RESET, 0);
    *(volatile uint32_t*)(stream + S_LENGTH) = SOUND_BYTES;
    *(volatile uint16_t*)(stream + S_LAST) = 1;
    *(volatile uint16_t*)(stream + S_FORMAT) = HDA_FORMAT;
    *(volatile uint32_t*)(stream + S_PIECES) = (uint32_t)pieces;
    *(volatile uint32_t*)(stream + S_PIECES + 4) = (uint32_t)(pieces >> 32);
    *control = HDA_STREAM << 20;
    *control = HDA_STREAM << 20 | S_RUN;
}
