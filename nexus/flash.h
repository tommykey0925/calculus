#ifndef NEXUS_FLASH_H
#define NEXUS_FLASH_H

#include "mens.h"
#include <string.h>

typedef enum { FLASH_OFF, FLASH_PROGRAM, FLASH_RUN } FlashMode;

// cells は命令専用。元の命令列と作業領域には別の配列を使う。
typedef struct {
    uint8_t *cells;
    size_t size;
    bool initialized;
    FlashMode mode;
    Mens cpu;
} MensFlash;

static inline bool flash_power_on(MensFlash *f, FlashMode mode)
{
    if (f->mode != FLASH_OFF || !f->cells || !f->size)
        return false;
    if (mode != FLASH_PROGRAM && !(mode == FLASH_RUN && f->initialized))
        return false;
    f->mode = mode;
    if (mode == FLASH_RUN)
        f->cpu = (Mens){.memory=f->cells, .size=f->size};
    return true;
}

static inline void flash_power_off(MensFlash *f)
{
    if (f->cpu.work)
        memset(f->cpu.work, 0, f->cpu.work_size);
    f->cpu = (Mens){0};
    f->mode = FLASH_OFF;
}

// モードと初回消去の印から決まる許可。書き込む内容の検査とは分ける。
typedef struct {
    NexusGate not_run, erase_n, erase, program_n, program;
} FlashPermissions;

static inline FlashPermissions flash_permissions(const MensFlash *f)
{
    bool run = f->mode == FLASH_RUN;
    bool powered = run || f->mode == FLASH_PROGRAM;
    FlashPermissions s;
    s.not_run = nexus_nand(run, run);
    s.erase_n = nexus_nand(powered, s.not_run.out);
    s.erase = nexus_nand(s.erase_n.out, s.erase_n.out);
    s.program_n = nexus_nand(s.erase.out, f->initialized);
    s.program = nexus_nand(s.program_n.out, s.program_n.out);
    return s;
}

static inline bool flash_erase(MensFlash *f)
{
    if (!flash_permissions(f).erase.out)
        return false;
    memset(f->cells, 0xff, f->size);
    f->initialized = true;
    return true;
}

// safe はそのビットを消去せずに書けるときに1。添字0が最下位。
typedef struct {
    NexusGate not_held[8], safe[8];
    NexusGate pair_n[4], pair[4], half_n[2], half[2];
    NexusGate needs_erase;
} FlashTransition;

static inline FlashTransition flash_transition(uint8_t held, uint8_t requested)
{
    FlashTransition s;
    for (unsigned i = 0; i < 8; ++i) {
        unsigned mask = 1u << i;
        bool bit = (held & mask) != 0;
        s.not_held[i] = nexus_nand(bit, bit);
        s.safe[i] = nexus_nand(s.not_held[i].out, (requested & mask) != 0);
    }
    for (unsigned i = 0; i < 4; ++i) {
        s.pair_n[i] = nexus_nand(s.safe[2*i].out, s.safe[2*i+1].out);
        s.pair[i] = nexus_nand(s.pair_n[i].out, s.pair_n[i].out);
    }
    for (unsigned i = 0; i < 2; ++i) {
        s.half_n[i] = nexus_nand(s.pair[2*i].out, s.pair[2*i+1].out);
        s.half[i] = nexus_nand(s.half_n[i].out, s.half_n[i].out);
    }
    s.needs_erase = nexus_nand(s.half[0].out, s.half[1].out);
    return s;
}

// passed は先頭から現在のバイトまでの合否。write は末尾でのみ有効。
typedef struct {
    NexusGate safe, passed_n, passed, write_n, write;
    MensFlag low, high;
} FlashScan;

static inline FlashScan flash_scan(bool prior, bool needs_erase, bool last)
{
    FlashScan s;
    s.safe = nexus_nand(needs_erase, needs_erase);
    s.passed_n = nexus_nand(prior, s.safe.out);
    s.passed = nexus_nand(s.passed_n.out, s.passed_n.out);
    // 前回の立ち上がり後は両段とも prior。命令取り込み用の信号は不要。
    MensPhase phase = {.clock_n = nexus_nand(false, false)};
    s.low = mens_flag_phase(&phase, prior, prior, s.passed.out);
    phase.clock_n = nexus_nand(true, true);
    s.high = mens_flag_phase(&phase, s.low.front.q.out, s.low.output.q.out, s.passed.out);
    s.write_n = nexus_nand(s.passed.out, last);
    s.write = nexus_nand(s.write_n.out, s.write_n.out);
    return s;
}

static inline bool flash_program(MensFlash *f, const uint8_t *source, size_t size)
{
    bool passed = flash_permissions(f).program.out;
    if (!passed || !source || size != f->size)
        return false;
    bool write = false;
    for (size_t i = 0; i < size; ++i) {
        FlashTransition byte = flash_transition(f->cells[i], source[i]);
        FlashScan s = flash_scan(passed, byte.needs_erase.out, i + 1 == size);
        passed = s.high.output.q.out;
        write = s.write.out;
    }
    if (!write)
        return false;
    memmove(f->cells, source, size);
    return true;
}

#endif
