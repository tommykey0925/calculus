#ifndef IMAGO_H
#define IMAGO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

struct imago {
    const uint8_t *memory;
    size_t size;
    size_t address;
    uint8_t reg;
    FILE *output;
    bool halted;
    FILE *errors;
    /* waiting は直前の LEGE が入力待ち。input_ready が真なら input は未読。 */
    bool waiting;
    bool input_ready;
    uint8_t input;
    /* 命令列とは別に、呼び出し側が保持する作業メモリ。 */
    uint8_t *work;
    size_t work_size;
};

struct instruction {
    uint8_t opcode;
    uint8_t value;
};

struct imago_trace {
    size_t address;
    size_t next_address;
    struct instruction ins;
    uint8_t reg;
    uint8_t next_reg;
    bool displayed;
    bool halted;
};

/* 使用中は呼び出し側で size バイトの配列を保持する。 */
struct imago imago_load(const uint8_t *memory, size_t size);
void imago_reset(struct imago *machine);
bool imago_fetch(const struct imago *machine, struct instruction *out);
/* 記録が不要なら trace に NULL を渡す。 */
bool imago_step(struct imago *machine, struct imago_trace *trace);

#endif
