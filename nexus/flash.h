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

static inline bool flash_erase(MensFlash *f)
{
    if (f->mode != FLASH_PROGRAM)
        return false;
    memset(f->cells, 0xff, f->size);
    f->initialized = true;
    return true;
}

static inline bool flash_program(MensFlash *f, const uint8_t *source, size_t size)
{
    if (f->mode != FLASH_PROGRAM || !f->initialized || !source || size != f->size)
        return false;
    // 一つでも消去が必要なら、先頭から一切変更しない。
    for (size_t i = 0; i < size; ++i)
        if ((f->cells[i] & source[i]) != source[i])
            return false;
    memmove(f->cells, source, size);
    return true;
}

#endif
