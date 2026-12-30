#ifndef IMAGO_H
#define IMAGO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct imago {
    const uint8_t *memory;
    size_t size;
    size_t address;
    uint8_t reg;
};

struct instruction {
    uint8_t opcode;
    uint8_t value;
};

/* 使用中は呼び出し側で size バイトの配列を保持する。 */
struct imago imago_load(const uint8_t *memory, size_t size);
void imago_reset(struct imago *machine);
bool imago_fetch(const struct imago *machine, struct instruction *out);

#endif
