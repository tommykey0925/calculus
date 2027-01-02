#ifndef NEXUS_FLASH_H
#define NEXUS_FLASH_H

#include "mens.h"
#include <string.h>

typedef enum { FLASH_OFF, FLASH_PROGRAM, FLASH_RUN } FlashMode;

// 立ち上がり直後の検査状態。前段と後段は同じ値を持つ。
typedef struct {
    size_t index;
    bool passed, done;
} FlashState;

// cells は命令専用。元の命令列と作業領域には別の配列を使う。
typedef struct {
    uint8_t *cells;
    size_t size;
    bool initialized;
    FlashMode mode;
    Mens cpu;
    FlashState scan;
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
    f->scan = (FlashState){0};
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

// 下位からの一致と、両方で1の桁があるかを別々に追う。
enum { FLASH_LENGTH_BITS = sizeof(size_t) * 8 };
typedef struct {
    NexusXor difference[FLASH_LENGTH_BITS];
    NexusGate match[FLASH_LENGTH_BITS], common[FLASH_LENGTH_BITS];
    NexusGate same[FLASH_LENGTH_BITS - 1], match_n[FLASH_LENGTH_BITS - 1];
    NexusGate common_n[FLASH_LENGTH_BITS - 1];
    NexusGate valid_n, valid, start_n, start;
} FlashRequest;

static inline FlashRequest flash_request(const MensFlash *f, size_t size)
{
    FlashRequest r;
    for (unsigned i = 0; i < FLASH_LENGTH_BITS; ++i) {
        size_t mask = (size_t)1 << i;
        r.difference[i] = nexus_xor((size & mask) != 0, (f->size & mask) != 0);
        bool different = r.difference[i].gates[3].out;
        // 排他的論理和の最初のゲートは、両方が1のときだけ0。
        bool both_n = r.difference[i].gates[0].out;
        if (i == 0) {
            r.match[0] = nexus_nand(different, different);
            r.common[0] = nexus_nand(both_n, both_n);
            continue;
        }
        unsigned prev = i - 1;
        r.same[prev] = nexus_nand(different, different);
        r.match_n[prev] = nexus_nand(r.match[prev].out, r.same[prev].out);
        r.match[i] = nexus_nand(r.match_n[prev].out, r.match_n[prev].out);
        r.common_n[prev] = nexus_nand(r.common[prev].out, r.common[prev].out);
        r.common[i] = nexus_nand(r.common_n[prev].out, both_n);
    }
    r.valid_n = nexus_nand(r.match[FLASH_LENGTH_BITS - 1].out,
                           r.common[FLASH_LENGTH_BITS - 1].out);
    r.valid = nexus_nand(r.valid_n.out, r.valid_n.out);
    r.start_n = nexus_nand(flash_permissions(f).program.out, r.valid.out);
    r.start = nexus_nand(r.start_n.out, r.start_n.out);
    return r;
}

// 消去を要求したときの次の保持値は、旧値と消去許可の論理和。
typedef struct {
    NexusGate not_held[8], out[8];
    uint8_t value;
} FlashErase;

static inline FlashErase flash_erase_byte(const FlashPermissions *p, uint8_t held)
{
    FlashErase e = {0};
    for (unsigned i = 0; i < 8; ++i) {
        unsigned mask = 1u << i;
        bool bit = (held & mask) != 0;
        e.not_held[i] = nexus_nand(bit, bit);
        e.out[i] = nexus_nand(e.not_held[i].out, p->erase_n.out);
        if (e.out[i].out)
            e.value |= (uint8_t)mask;
    }
    return e;
}

static inline bool flash_erase(MensFlash *f)
{
    FlashPermissions p = flash_permissions(f);
    if (!p.erase.out)
        return false;
    for (size_t i = 0; i < f->size; ++i) {
        // 初回は旧値にかかわらず1になるので、未初期化の配列を読まない。
        uint8_t held = f->initialized ? f->cells[i] : 0;
        f->cells[i] = flash_erase_byte(&p, held).value;
    }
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

// 検査中の位置に1を足し、長さと下位から順に照合する。
typedef struct {
    NexusXor sum, difference;
    NexusGate same, match_n, match;
} FlashEndBit;

typedef struct {
    NexusXor low;
    NexusGate low_sum;
    size_t next;
    FlashEndBit upper[sizeof(size_t) * 8 - 1];
    NexusGate carry[sizeof(size_t) * 8 - 2];
    bool last;
} FlashEnd;

static inline FlashEnd flash_end(size_t index, size_t size)
{
    FlashEnd end;
    // 最下位は必ず反転するので、元の桁が異なれば一致。桁上げは元の値。
    bool carry = (index & 1) != 0;
    end.low_sum = nexus_nand(carry, carry);
    end.next = end.low_sum.out;
    end.low = nexus_xor(carry, (size & 1) != 0);
    bool match = end.low.gates[3].out;
    for (unsigned i = 1; i < sizeof(size_t) * 8; ++i) {
        size_t mask = (size_t)1 << i;
        FlashEndBit *bit = &end.upper[i - 1];
        bit->sum = nexus_xor((index & mask) != 0, carry);
        if (bit->sum.gates[3].out)
            end.next |= mask;
        bit->difference = nexus_xor(bit->sum.gates[3].out, (size & mask) != 0);
        bool different = bit->difference.gates[3].out;
        bit->same = nexus_nand(different, different);
        bit->match_n = nexus_nand(match, bit->same.out);
        bit->match = nexus_nand(bit->match_n.out, bit->match_n.out);
        match = bit->match.out;
        if (i + 1 < sizeof(size_t) * 8) {
            bool carry_n = bit->sum.gates[0].out;
            end.carry[i - 1] = nexus_nand(carry_n, carry_n);
            carry = end.carry[i - 1].out;
        }
    }
    end.last = match;
    return end;
}

// passed は先頭から現在のバイトまでの合否。write は末尾でのみ有効。
typedef struct {
    NexusGate safe, passed_n, passed, write_n, write;
    MensPhase low, high;
    MensFlag pass_low, pass_high;
    NexusGate start_n, done, done_n, done_input, finish_n, finish;
    NexusGate index_n[sizeof(size_t) * 8], index_input[sizeof(size_t) * 8];
    MensFlag done_low, done_high;
} FlashScan;

static inline FlashScan flash_scan(FlashState old, bool needs_erase, size_t size, bool start)
{
    size_t index = old.index;
    bool prior = old.passed, active = !old.done;
    FlashEnd end = flash_end(index, size);
    FlashScan s = {0};
    s.start_n = nexus_nand(start, start);
    s.safe = nexus_nand(needs_erase, needs_erase);
    s.passed_n = nexus_nand(prior, s.safe.out);
    s.passed = nexus_nand(s.passed_n.out, s.start_n.out);
    // active は終了の後段の反転出力。最上位の一致を反転する前の線を使う。
    bool last_n = end.upper[sizeof(size_t) * 8 - 2].match_n.out;
    s.done = nexus_nand(active, last_n);
    // 開始時は終了と位置を0にする。合否と同じ開始信号の反転を使う。
    s.done_n = nexus_nand(s.done.out, s.start_n.out);
    s.done_input = nexus_nand(s.done_n.out, s.done_n.out);
    size_t next = 0;
    for (unsigned i = 0; i < sizeof(size_t) * 8; ++i) {
        size_t mask = (size_t)1 << i;
        s.index_n[i] = nexus_nand((end.next & mask) != 0, s.start_n.out);
        s.index_input[i] = nexus_nand(s.index_n[i].out, s.index_n[i].out);
        if (s.index_input[i].out)
            next |= mask;
    }
    // 立ち上がり後は両段が等しい。合否、位置、終了に同じクロックを渡す。
    s.low.clock_n = nexus_nand(false, false);
    s.pass_low = mens_flag_phase(&s.low, prior, prior, s.passed.out);
    s.done_low = mens_flag_phase(&s.low, old.done, old.done, s.done_input.out);
    mens_address_phase(&s.low, index, index, next);
    s.high.clock_n = nexus_nand(true, true);
    s.pass_high = mens_flag_phase(&s.high, s.pass_low.front.q.out,
                                 s.pass_low.output.q.out, s.passed.out);
    mens_address_phase(&s.high, s.low.front, s.low.output, next);
    s.done_high = mens_flag_phase(&s.high, s.done_low.front.q.out,
                                 s.done_low.output.q.out, s.done_input.out);
    // 未終了から終了に変わる回だけ。開始中は末尾でも終了しない。
    s.finish_n = nexus_nand(active, s.done_input.out);
    s.finish = nexus_nand(s.finish_n.out, s.finish_n.out);
    s.write_n = nexus_nand(s.passed.out, s.finish.out);
    s.write = nexus_nand(s.write_n.out, s.write_n.out);
    return s;
}

static inline FlashState flash_state(const FlashScan *s)
{
    return (FlashState){s->high.output, s->pass_high.output.q.out, s->done_high.output.q.out};
}

// 同じ位置の保持値を上位、要求値を下位に配線する。
typedef struct {
    size_t levels;
    NexusGate inverted[FLASH_LENGTH_BITS];
    MensRowChoice path[FLASH_LENGTH_BITS];
    uint8_t held, requested;
} FlashSelection;

static inline bool flash_select(FlashSelection *s, const MensFlash *f,
                                const uint8_t *source, size_t size)
{
    *s = (FlashSelection){0};
    size_t index = f->scan.index;
    if (f->scan.done || index >= size || size != f->size || !f->cells || !source)
        return false;
    // 最大の有効位置を右にずらせば、容量が最大値でも桁数が求まる。
    for (size_t top = size - 1; top; top >>= 1) {
        bool right = ((index >> s->levels) & 1) != 0;
        s->inverted[s->levels++] = nexus_nand(right, right);
    }
    MensRowInputs inputs = {f->cells, source, 1, index, s->inverted, s->path};
    uint16_t pair = mens_row_tree(&inputs, 0, size, s->levels);
    s->held = (uint8_t)(pair >> 8);
    s->requested = (uint8_t)pair;
    return true;
}

// 最後の検査で確定した許可とその反転を全ビットに配る。
typedef struct {
    NexusGate keep_n[8], take_n[8], out[8];
    uint8_t value;
} FlashTransfer;

static inline FlashTransfer flash_transfer(const FlashScan *s, uint8_t held, uint8_t requested)
{
    FlashTransfer t = {0};
    for (unsigned i = 0; i < 8; ++i) {
        unsigned mask = 1u << i;
        t.keep_n[i] = nexus_nand(s->write_n.out, (held & mask) != 0);
        t.take_n[i] = nexus_nand(s->write.out, (requested & mask) != 0);
        t.out[i] = nexus_nand(t.keep_n[i].out, t.take_n[i].out);
        if (t.out[i].out)
            t.value |= (uint8_t)mask;
    }
    return t;
}

static inline bool flash_program(MensFlash *f, const uint8_t *source, size_t size)
{
    bool start = flash_request(f, size).start.out;
    // 回路の判定とは独立に、配列の接続と長さを確認する。
    if (!start || !source || !f->cells || !size || size != f->size)
        return false;
    FlashScan s = flash_scan(f->scan, false, size, start);
    f->scan = flash_state(&s);
    while (s.done_high.output.not_q.out) {
        FlashSelection selected;
        if (!flash_select(&selected, f, source, size))
            return false;
        FlashTransition byte = flash_transition(selected.held, selected.requested);
        s = flash_scan(f->scan, byte.needs_erase.out, size, false);
        f->scan = flash_state(&s);
    }
    for (size_t i = 0; i < size; ++i)
        f->cells[i] = flash_transfer(&s, f->cells[i], source[i]).value;
    return s.write.out;
}

#endif
