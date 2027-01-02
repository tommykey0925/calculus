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

// 同じ行選択線を使う16桁の信号をまとめて記録する。
typedef struct {
    bool used;
    uint16_t left, right, left_n, right_n, out;
} MensRowChoice;

typedef struct {
    MemoriaCell front, output;
} MensFlag;

// 同じ回路をクロックの各レベルで観測した記録。
typedef struct {
    NexusGate clock_n, load_n, load;
    MemoriaStep input_stage[sizeof(size_t)], address[sizeof(size_t)];
    MemoriaStep acc_front, acc;
    MensFlag waiting, input_ready, halted;
    size_t front, output;
} MensPhase;

static inline MensPhase mens_clock(bool high, bool fetch)
{
    MensPhase p = {0};
    p.clock_n = nexus_nand(high, high);
    p.load_n = nexus_nand(fetch, p.clock_n.out);
    p.load = nexus_nand(p.load_n.out, p.load_n.out);
    return p;
}

typedef struct {
    size_t rows, row, levels;
    NexusGate inverted[sizeof(size_t) * 8];
    MensRowChoice path[sizeof(size_t) * 8];
    // 固定部、番地の各桁、作業メモリの各番地の順に上限を確保する。
    NexusGate gates[512 + 18 * sizeof(size_t) * 8 + 8 * 16 + (10 + 24) * 256];
    size_t count, cells, work_start;
    size_t opcode_address, operand_address, sequential;
    bool aligned, below_size, target_valid;
    bool fetch, halt_request, decode[10], zero, take, read, write, display, emit, store;
    MemoriaStep opcode, operand;
    MemoriaCell waiting, input_ready, halted;
    MensAddition add;
    MensPhase low, high;
    MemoriaStep acc, work[256];
    MemoriaStep work_front[256], work_low[256], work_high_front[256];
    bool select[256], select_n[256];
} MensSignals;

static inline size_t mens_gates(const MensSignals *s)
{
    size_t choices = s->rows ? s->rows - 1 : 0;
    return s->levels + 48 * choices + s->count + 3 + 72 + 6 * 4
           + 32 * (4 + 2 * sizeof(size_t) + 2 * s->cells);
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
                                bool enable, unsigned first, unsigned end)
{
    bool match_n = false;
    for (unsigned i = first; i < end; ++i) {
        const MemoriaCell *bit = &bus->bits[i];
        bool match = i == first ? enable : mens_invert(s, match_n);
        match_n = mens_gate(s, match, (pattern & (1u << i)) ? bit->q.out : bit->not_q.out);
    }
    return match_n;
}

static inline bool mens_matches(MensSignals *s, const MemoriaStep *bus, unsigned pattern)
{
    return mens_invert(s, mens_match_n(s, bus, pattern, true, 0, 8));
}

// 接続した番地の選択を二つずつまとめる。余った1本は次の段に直結する。
static inline bool mens_select_work(MensSignals *s)
{
    bool inactive[256];
    s->work_start = s->count;
    bool upper = false;
    for (unsigned i = 0; i < s->cells; ++i) {
        if (i % 16 == 0)
            upper = mens_invert(s, mens_match_n(s, &s->operand, i, s->decode[9], 4, 8));
        inactive[i] = mens_match_n(s, &s->operand, i, upper, 0, 4);
        s->select_n[i] = inactive[i];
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

static inline uint8_t mens_choose_byte(MensSignals *s, MensSelect lines, uint8_t a, uint8_t b)
{
    uint8_t result = 0;
    for (unsigned mask = 1; mask <= 128; mask <<= 1)
        if (mens_choose(s, lines, (a & mask) != 0, (b & mask) != 0))
            result |= (uint8_t)mask;
    return result;
}

static inline uint8_t mens_bus_select(MensSignals *s, bool select, uint8_t a, uint8_t b)
{
    return mens_choose_byte(s, mens_select_lines(s, select), a, b);
}

static inline void mens_byte_phase(const MensPhase *p, MemoriaStep *front, MemoriaStep *output,
                                   uint8_t previous_front, uint8_t old, uint8_t data)
{
    *front = memoria_step(previous_front, data, p->clock_n.out);
    *output = memoria_step(old, front->value, p->clock_n.a);
}

// 偶数開始なら同じ行の値は最下位を1にした番地にある。
static inline void mens_fetch_addresses(MensSignals *s, size_t pc)
{
    s->aligned = mens_invert(s, (pc & 1) != 0);
    s->opcode_address = pc;
    s->operand_address = pc | 1;
    s->sequential = pc & 1;
    bool carry = true;
    for (size_t mask = 2; mask; mask <<= 1) {
        bool old = (pc & mask) != 0;
        bool pair = mens_gate(s, old, carry);
        bool left = mens_gate(s, old, pair);
        bool sum = mens_gate(s, left, mens_gate(s, carry, pair));
        carry = mens_invert(s, pair);
        if (sum)
            s->sequential |= mask;
    }
}

// 値の番地から命令列の長さを引く。差は作らず、借りだけを上位へ渡す。
static inline bool mens_below_size(MensSignals *s, size_t size, bool size_n[])
{
    bool borrow = false;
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

static inline size_t mens_address_input(MensSignals *s, bool done)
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
    // 低い間に完了が取り消されても、前段に古い候補を残さない。
    MensSelect update = mens_select_lines(s, done);
    for (size_t mask = 1; mask; mask <<= 1)
        if (mens_choose(s, update, (candidate & mask) != 0, (pc & mask) != 0))
            result |= mask;
    return result;
}

typedef struct {
    bool wait, ready;
} MensInputNext;

static inline MensInputNext mens_input_next(MensSignals *s, MensSelect input, bool waiting, bool ready)
{
    bool wait = mens_choose(s, input, mens_invert(s, ready), waiting);
    return (MensInputNext){wait, mens_both(s, input.inverted, ready)};
}

static inline MensFlag mens_flag_phase(const MensPhase *p, bool front, bool value, bool data)
{
    MensFlag flag;
    flag.front = memoria_cell(front, data, p->clock_n.out);
    flag.output = memoria_cell(value, flag.front.q.out, p->clock_n.a);
    return flag;
}

static inline void mens_acc_phase(MensPhase *p, uint8_t front, uint8_t reg, uint8_t data)
{
    mens_byte_phase(p, &p->acc_front, &p->acc, front, reg, data);
}

static inline void mens_address_phase(MensPhase *p, size_t front, size_t pc, size_t data)
{
    p->front = p->output = 0;
    for (size_t i = 0; i < sizeof pc; ++i) {
        size_t shift = i * 8;
        p->input_stage[i] = memoria_step((uint8_t)(front >> shift),
                                         (uint8_t)(data >> shift), p->clock_n.out);
        p->front |= (size_t)p->input_stage[i].value << shift;
    }
    for (size_t i = 0; i < sizeof pc; ++i) {
        size_t shift = i * 8;
        p->address[i] = memoria_step((uint8_t)(pc >> shift), p->input_stage[i].value,
                                     p->clock_n.a);
        p->output |= (size_t)p->address[i].value << shift;
    }
}

// 完全な行を下位番地側から二つずつまとめる。片側だけなら直結する。
typedef struct {
    const uint8_t *high, *low;
    size_t stride, row;
    const NexusGate *inverted;
    MensRowChoice *path;
} MensRowInputs;

static inline uint16_t mens_row_tree(const MensRowInputs *s, size_t first,
                                     size_t rows, size_t levels)
{
    if (rows == 1) {
        size_t offset = s->stride * first;
        return (uint16_t)((unsigned)s->high[offset] << 8 | s->low[offset]);
    }
    size_t bit = levels - 1;
    size_t half = (size_t)1 << bit;
    if (rows <= half)
        return mens_row_tree(s, first, rows, bit);
    uint16_t left = mens_row_tree(s, first, half, bit);
    uint16_t right = mens_row_tree(s, first + half, rows - half, bit);
    // 各桁の否定論理積を16本並列で評価。記録は選択行を含む経路だけ残す。
    NexusGate line = s->inverted[bit];
    uint16_t left_n = (uint16_t)~(left & (line.out ? UINT16_MAX : 0));
    uint16_t right_n = (uint16_t)~(right & (line.a ? UINT16_MAX : 0));
    uint16_t out = (uint16_t)~(left_n & right_n);
    if (first <= s->row && s->row < first + rows)
        s->path[bit] = (MensRowChoice){true, left, right, left_n, right_n, out};
    return out;
}

static inline uint16_t mens_rows(MensSignals *s, const uint8_t *memory,
                                 size_t first, size_t rows, size_t levels)
{
    MensRowInputs inputs = {memory, memory + 1, 2, s->row, s->inverted, s->path};
    return mens_row_tree(&inputs, first, rows, levels);
}

static inline void mens_latch_instruction(MensSignals *s, uint16_t word, bool load)
{
    s->opcode = memoria_step(s->opcode.value, (uint8_t)(word >> 8), load);
    s->operand = memoria_step(s->operand.value, (uint8_t)word, load);
}

static inline void mens_instruction(MensSignals *s, const Mens *m)
{
    s->rows = m->memory ? m->size / 2 : 0;
    s->row = s->opcode_address >> 1;
    for (size_t span = 1; span < s->rows; span <<= 1) {
        bool right = (s->row & span) != 0;
        s->inverted[s->levels++] = nexus_nand(right, right);
    }
    s->low = mens_clock(false, s->fetch);
    bool load = s->low.load.out && s->row < s->rows;
    uint16_t word = load ? mens_rows(s, m->memory, 0, s->rows, s->levels) : 0;
    mens_latch_instruction(s, word, load);
}

static inline bool mens_fetch_enable(MensSignals *s, const Mens *m, bool size_n[])
{
    bool running = mens_invert(s, m->halted);
    bool active = mens_both(s, m->memory != NULL, running);
    mens_fetch_addresses(s, m->address);
    s->below_size = mens_below_size(s, m->size, size_n);
    s->fetch = mens_both(s, active, mens_both(s, s->aligned, s->below_size));
    return running;
}

static inline bool mens_halt_next(MensSignals *s, bool running, bool request)
{
    return mens_gate(s, running, mens_invert(s, request));
}

static inline bool mens_step(Mens *m, MensSignals *s)
{
    *s = (MensSignals){0};
    size_t pc = m->address;
    bool size_n[sizeof(size_t) * 8];
    bool running = mens_fetch_enable(s, m, size_n);
    mens_instruction(s, m);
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
        d[i] = mens_invert(s, mens_match_n(s, &s->opcode, i, enabled, 0, 4));
        known = mens_either(s, known, d[i]);
    }
    bool unknown_n = mens_gate(s, s->fetch, mens_invert(s, known));
    bool unknown = mens_invert(s, unknown_n);
    s->zero = mens_zero(s, m->reg);
    bool plain = mens_matches(s, &s->operand, 0);
    bool branch = mens_both(s, s->target_valid, mens_either(s, d[7], d[8]));
    s->take = mens_both(s, branch, mens_either(s, d[8], mens_both(s, d[7], s->zero)));
    // Cは配列から接続できるバイト数だけを決める。命令の値とは比較しない。
    s->cells = !m->work ? 0 : m->work_size < 256 ? m->work_size : 256;
    s->store = mens_select_work(s);
    bool halt_n = mens_gate(s, plain, d[4]);
    s->halt_request = mens_gate(s, unknown_n, halt_n);
    bool stopped = mens_halt_next(s, running, s->halt_request);
    // 有効な LEGE の反転を待機と未読で共用する。
    bool input_n = mens_gate(s, plain, d[5]);
    MensSelect input = {mens_invert(s, input_n), input_n};
    s->read = mens_both(s, input.direct, m->input_ready);
    MensInputNext flags = mens_input_next(s, input, m->waiting, m->input_ready);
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
    data = mens_bus_select(s, s->write, data, m->reg);
    bool done = mens_either(s, s->write, branch);
    done = mens_either(s, done, mens_gate(s, mens_invert(s, s->store), halt_n));
    done = mens_either(s, done, mens_either(s, s->display, s->emit));
    size_t next = mens_address_input(s, done);
    // 前の立ち上がりで両段が同じ値になったところから始める。
    mens_address_phase(&s->low, pc, pc, next);
    mens_acc_phase(&s->low, m->reg, m->reg, data);
    s->low.waiting = mens_flag_phase(&s->low, m->waiting, m->waiting, flags.wait);
    s->low.input_ready = mens_flag_phase(&s->low, m->input_ready, m->input_ready, flags.ready);
    s->low.halted = mens_flag_phase(&s->low, m->halted, m->halted, stopped);
    s->high = mens_clock(true, s->fetch);
    s->high.halted = mens_flag_phase(&s->high, s->low.halted.front.q.out,
                                     s->low.halted.output.q.out, stopped);
    s->high.waiting = mens_flag_phase(&s->high, s->low.waiting.front.q.out,
                                      s->low.waiting.output.q.out, flags.wait);
    s->high.input_ready = mens_flag_phase(&s->high, s->low.input_ready.front.q.out,
                                          s->low.input_ready.output.q.out, flags.ready);
    mens_acc_phase(&s->high, s->low.acc_front.value, s->low.acc.value, data);
    s->acc = s->high.acc;
    mens_address_phase(&s->high, s->low.front, s->low.output, next);
    m->address = s->high.output;
    s->halted = s->high.halted.output;
    s->waiting = s->high.waiting.output;
    s->input_ready = s->high.input_ready.output;
    m->waiting = s->waiting.q.out;
    m->input_ready = s->input_ready.q.out;
    m->halted = s->halted.q.out;
    for (unsigned i = 0; i < s->cells; ++i) {
        MensSelect lines = {s->select[i], s->select_n[i]};
        uint8_t old = m->work[i];
        uint8_t candidate = mens_choose_byte(s, lines, m->reg, old);
        mens_byte_phase(&s->low, &s->work_front[i], &s->work_low[i], old, old, candidate);
        mens_byte_phase(&s->high, &s->work_high_front[i], &s->work[i],
                        s->work_front[i].value, s->work_low[i].value, candidate);
        if (s->select[i])
            m->work[i] = s->work[i].value;
    }
    m->reg = s->acc.value;
    return done;
}

#endif
