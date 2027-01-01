#ifndef NEXUS_MENS_H
#define NEXUS_MENS_H

#include "byte.h"
#include <assert.h>
#include <stdio.h>

typedef struct {
    const uint8_t *memory;
    size_t size, address;
    uint8_t reg, input;
    bool waiting, input_ready, halted;
    uint8_t *work;
    size_t work_size;
    FILE *output, *errors;
} Mens;

typedef struct {
    // 固定部、番地の各桁、作業メモリの各番地の順に上限を確保する。
    NexusGate gates[512 + 18 * sizeof(size_t) * 8 + 18 * 256];
    size_t count, cells, work_start;
    size_t opcode_address, operand_address, sequential;
    bool no_wrap, below_size, target_valid;
    bool fetch, decode[10], zero, take, read, write, display, emit, store;
    MemoriaStep opcode, operand;
    MemoriaCell waiting, input_ready, halted;
    MensAddition add;
    MemoriaStep acc, address[sizeof(size_t)], work[256];
    bool select[256];
} MensSignals;

static inline size_t mens_gates(const MensSignals *s)
{
    return s->count + 72 + 3 * 4 + 32 * (3 + sizeof(size_t) + s->cells);
}

static inline bool mens_gate(MensSignals *s, bool a, bool b)
{
    assert(s->count < sizeof s->gates / sizeof s->gates[0]);
    NexusGate g = nexus_nand(a, b);
    s->gates[s->count++] = g;
    return g.out;
}

static inline bool mens_invert(MensSignals *s, bool a)
{
    return mens_gate(s, a, a);
}

static inline bool mens_both(MensSignals *s, bool a, bool b)
{
    return mens_invert(s, mens_gate(s, a, b));
}

static inline bool mens_either(MensSignals *s, bool a, bool b)
{
    bool left = mens_invert(s, a);
    return mens_gate(s, left, mens_invert(s, b));
}

// pattern は固定配線。各桁でラッチの正出力か反転出力を使う。
static inline bool mens_match_n(MensSignals *s, const MemoriaStep *bus, unsigned pattern,
                                bool enable, unsigned width)
{
    bool match_n = false;
    for (unsigned i = 0; i < width; ++i) {
        const MemoriaCell *bit = &bus->bits[i];
        bool match = i ? mens_invert(s, match_n) : enable;
        match_n = mens_gate(s, match, (pattern & (1u << i)) ? bit->q.out : bit->not_q.out);
    }
    return match_n;
}

static inline bool mens_matches(MensSignals *s, const MemoriaStep *bus, unsigned pattern)
{
    return mens_invert(s, mens_match_n(s, bus, pattern, true, 8));
}

// 接続した番地の選択を二つずつまとめる。余った1本は次の段に直結する。
static inline bool mens_select_work(MensSignals *s)
{
    bool inactive[256];
    s->work_start = s->count;
    for (unsigned i = 0; i < s->cells; ++i) {
        inactive[i] = mens_match_n(s, &s->operand, i, s->decode[9], 8);
        s->select[i] = mens_invert(s, inactive[i]);
    }
    if (s->cells < 2)
        return s->cells == 1 && s->select[0];
    for (size_t n = s->cells; n > 2; n = (n + 1) / 2) {
        for (size_t i = 0; i < n; i += 2)
            inactive[i / 2] = i + 1 < n ? mens_both(s, inactive[i], inactive[i + 1])
                                        : inactive[i];
    }
    return mens_gate(s, inactive[0], inactive[1]);
}

// 命令実行前のレジスタ値にはラッチの反転出力がない。
static inline bool mens_zero(MensSignals *s, uint8_t reg)
{
    bool zero = true;
    for (unsigned mask = 1; mask <= 128; mask <<= 1)
        zero = mens_both(s, zero, mens_invert(s, (reg & mask) != 0));
    return zero;
}

typedef struct {
    bool direct, inverted;
} MensSelect;

// 選択信号とその反転を全桁に配る。
static inline MensSelect mens_select_lines(MensSignals *s, bool select)
{
    return (MensSelect){select, mens_invert(s, select)};
}

static inline bool mens_choose(MensSignals *s, MensSelect lines, bool a, bool b)
{
    bool left = mens_gate(s, lines.direct, a);
    bool right = mens_gate(s, lines.inverted, b);
    return mens_gate(s, left, right);
}

static inline uint8_t mens_bus_select(MensSignals *s, bool select, uint8_t a, uint8_t b)
{
    uint8_t result = 0;
    MensSelect lines = mens_select_lines(s, select);
    for (unsigned mask = 1; mask <= 128; mask <<= 1)
        if (mens_choose(s, lines, (a & mask) != 0, (b & mask) != 0))
            result |= (uint8_t)mask;
    return result;
}

// 上位桁は、奇数開始のときだけ順次番地と同じ繰り上がりを使う。
static inline bool mens_fetch_addresses(MensSignals *s, size_t pc)
{
    MensSelect odd = mens_select_lines(s, (pc & 1) != 0);
    s->opcode_address = pc;
    s->operand_address = odd.inverted;
    s->sequential = odd.direct;
    bool carry = true;
    for (size_t mask = 2; mask; mask <<= 1) {
        bool old = (pc & mask) != 0;
        bool pair = mens_gate(s, old, carry);
        bool left = mens_gate(s, old, pair);
        bool sum = mens_gate(s, left, mens_gate(s, carry, pair));
        carry = mens_invert(s, pair);
        if (sum)
            s->sequential |= mask;
        if (mens_choose(s, odd, sum, old))
            s->operand_address |= mask;
    }
    return carry;
}

// 値の番地から命令列の長さを引く。差は作らず、借りだけを上位へ渡す。
static inline bool mens_below_size(MensSignals *s, size_t size, bool size_n[])
{
    // 値の番地の最下位を反転すると開始番地の最下位に戻る。
    bool borrow = mens_both(s, (s->opcode_address & 1) != 0, (size & 1) != 0);
    for (size_t bit = 1, mask = 2; mask; mask <<= 1, ++bit) {
        bool a = (s->operand_address & mask) != 0;
        bool b = (size & mask) != 0;
        bool generate_n = mens_gate(s, mens_invert(s, a), b);
        size_n[bit] = mens_invert(s, b);
        bool propagate = mens_gate(s, a, size_n[bit]);
        borrow = mens_gate(s, generate_n, mens_gate(s, propagate, borrow));
    }
    return borrow;
}

// 偶数の分岐先に1を足すと最下位は1。長さを引いても最下位から借りない。
static inline bool mens_target_fits(MensSignals *s, size_t size, const bool size_n[])
{
    bool borrow = false;
    for (unsigned i = 1; i < 8; ++i) {
        const MemoriaCell *bit = &s->operand.bits[i];
        bool generate_n = mens_gate(s, bit->not_q.out, (size & (1u << i)) != 0);
        bool propagate = mens_gate(s, bit->q.out, size_n[i]);
        borrow = mens_gate(s, generate_n, mens_gate(s, propagate, borrow));
    }
    // 上位桁の番地は0。長さの桁が1なら借り、0なら下位の借りを渡す。
    for (size_t i = 8; i < sizeof size * 8; ++i)
        borrow = mens_gate(s, size_n[i], mens_invert(s, borrow));
    return borrow;
}

static inline size_t mens_next_address(MensSignals *s, bool done)
{
    size_t pc = s->opcode_address;
    size_t result = 0;
    MensSelect branch = mens_select_lines(s, s->take);
    size_t candidate = 0;
    for (size_t mask = 1; mask; mask <<= 1) {
        // 分岐先は8ビット。上位桁には順次番地だけを通す。
        bool seq = (s->sequential & mask) != 0;
        if (mask <= UINT8_MAX ? mens_choose(s, branch, (s->operand.value & mask) != 0, seq)
                              : mens_both(s, branch.inverted, seq))
            candidate |= mask;
    }
    // 全桁の候補を確定してから、命令完了時だけ番地を書き換える。
    for (size_t i = 0; i < sizeof pc; ++i) {
        size_t shift = i * 8;
        s->address[i] = memoria_step((uint8_t)(pc >> shift),
                                     (uint8_t)(candidate >> shift), done);
        result |= (size_t)s->address[i].value << shift;
    }
    return result;
}

static inline bool mens_step(Mens *m, MensSignals *s)
{
    *s = (MensSignals){0};
    size_t pc = m->address;
    bool active = mens_both(s, m->memory != NULL, mens_invert(s, m->halted));
    bool carry = mens_fetch_addresses(s, pc);
    s->no_wrap = mens_gate(s, (pc & 1) != 0, carry);
    bool size_n[sizeof(size_t) * 8];
    s->below_size = mens_below_size(s, m->size, size_n);
    s->fetch = mens_both(s, active, mens_both(s, s->no_wrap, s->below_size));
    // 回路の許可とは別に、Cで両ポートの実際の添字を保護する。
    bool load = s->fetch && m->memory && s->opcode_address < m->size &&
                s->operand_address < m->size;
    s->opcode = memoria_step(0, load ? m->memory[s->opcode_address] : 0, load);
    s->operand = memoria_step(0, load ? m->memory[s->operand_address] : 0, load);
    uint8_t value = s->operand.value;
    bool fits = mens_target_fits(s, m->size, size_n);
    s->target_valid = mens_both(s, s->operand.bits[0].not_q.out, fits);
    // 命令番号01〜09は上位4桁が共通。読み出せなければ全命令を無効にする。
    bool enabled = s->fetch;
    for (unsigned bit = 4; bit < 8; ++bit)
        enabled = mens_both(s, enabled, s->opcode.bits[bit].not_q.out);
    bool *d = s->decode;
    bool known = false;
    for (unsigned i = 1; i <= 9; ++i) {
        d[i] = mens_invert(s, mens_match_n(s, &s->opcode, i, enabled, 4));
        known = mens_either(s, known, d[i]);
    }
    bool unknown = mens_both(s, s->fetch, mens_invert(s, known));
    s->zero = mens_zero(s, m->reg);
    bool plain = mens_matches(s, &s->operand, 0);
    bool branch = mens_both(s, s->target_valid, mens_either(s, d[7], d[8]));
    s->take = mens_both(s, branch, mens_either(s, d[8], mens_both(s, d[7], s->zero)));
    // Cは配列から接続できるバイト数だけを決める。命令の値とは比較しない。
    s->cells = !m->work ? 0 : m->work_size < 256 ? m->work_size : 256;
    s->store = mens_select_work(s);
    bool halt = mens_both(s, plain, d[4]);
    bool input = mens_both(s, plain, d[5]);
    s->read = mens_both(s, input, m->input_ready);
    bool decimal = mens_both(s, plain, d[3]);
    bool raw = mens_both(s, plain, d[6]);
    bool sent = false;
    if (m->output && (decimal || raw)) {
        int status = decimal ? fprintf(m->output, "%u", (unsigned)m->reg)
                             : fputc(m->reg, m->output);
        sent = status >= 0 && fflush(m->output) == 0;
    }
    s->display = mens_both(s, decimal, sent);
    s->emit = mens_both(s, raw, sent);
    if (unknown && m->errors) {
        fprintf(m->errors, "番地%zu: 未知の命令 %02X\n", pc, (unsigned)s->opcode.value);
        fflush(m->errors);
    }

    s->add = mens_add(m->reg, value);
    uint8_t data = mens_bus_select(s, d[2], s->add.sum, value);
    data = mens_bus_select(s, s->read, m->input, data);
    s->write = mens_either(s, s->read, mens_either(s, d[1], d[2]));
    s->acc = memoria_step(m->reg, data, s->write);
    bool done = mens_either(s, s->write, branch);
    done = mens_either(s, done, mens_either(s, s->store, halt));
    done = mens_either(s, done, mens_either(s, s->display, s->emit));
    m->address = mens_next_address(s, done);
    // 未読を消す前の値で、同じ入力命令が待機するかを決める。
    s->waiting = memoria_cell(m->waiting, mens_invert(s, m->input_ready), input);
    s->input_ready = memoria_cell(m->input_ready, false, s->read);
    s->halted = memoria_cell(m->halted, true, mens_either(s, unknown, halt));
    m->waiting = s->waiting.q.out;
    m->input_ready = s->input_ready.q.out;
    m->halted = s->halted.q.out;
    for (unsigned i = 0; i < s->cells; ++i) {
        s->work[i] = memoria_step(m->work[i], m->reg, s->select[i]);
        if (s->select[i])
            m->work[i] = s->work[i].value;
    }
    m->reg = s->acc.value;
    return done;
}

#endif
