#ifndef NEXUS_BYTE_H
#define NEXUS_BYTE_H

#include "nexus.h"
#include <stdint.h>

typedef struct {
    NexusXor pair, sum;
    NexusGate carry;
} MensStage;

typedef struct {
    MensStage bits[8];
    uint8_t sum;
} MensAddition;

static inline MensAddition mens_add(uint8_t a, uint8_t b)
{
    MensAddition result = {0};
    bool carry = false;
    for (unsigned i = 0; i < 8; ++i) {
        unsigned mask = 1u << i;
        MensStage *s = &result.bits[i];
        s->pair = nexus_xor((a & mask) != 0, (b & mask) != 0);
        s->sum = nexus_xor(s->pair.gates[3].out, carry);
        s->carry = nexus_nand(s->pair.gates[0].out, s->sum.gates[0].out);
        carry = s->carry.out;
        if (s->sum.gates[3].out)
            result.sum |= (uint8_t)mask;
    }
    return result;
}

typedef struct {
    NexusGate set_n, reset_n, q, not_q;
    bool first_not_q;
} MemoriaCell;

typedef struct {
    MemoriaCell bits[8];
    uint8_t value;
} MemoriaStep;

static inline MemoriaCell memoria_cell(bool old, bool data, bool enable)
{
    MemoriaCell c;
    c.set_n = nexus_nand(data, enable);
    c.reset_n = nexus_nand(c.set_n.out, enable);
    // 前回の出力から帰還を一周させ、反転出力を確定する。
    c.first_not_q = nexus_nand(c.reset_n.out, old).out;
    c.q = nexus_nand(c.set_n.out, c.first_not_q);
    c.not_q = nexus_nand(c.reset_n.out, c.q.out);
    c.q = nexus_nand(c.set_n.out, c.not_q.out);
    return c;
}

static inline MemoriaStep memoria_step(uint8_t old, uint8_t data, bool enable)
{
    MemoriaStep next = {0};
    for (unsigned i = 0; i < 8; ++i) {
        unsigned mask = 1u << i;
        next.bits[i] = memoria_cell((old & mask) != 0, (data & mask) != 0, enable);
        if (next.bits[i].q.out)
            next.value |= (uint8_t)mask;
    }
    return next;
}

#endif
