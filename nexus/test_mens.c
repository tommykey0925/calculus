#include "flash.h"
#include "../imago/imago.h"
#include <assert.h>
#include <string.h>

static unsigned steps, seen;

static void check_flag(const MemoriaCell *bit, bool old, bool enable, bool value)
{
    assert(bit->set_n.b == enable && bit->reset_n.b == enable);
    assert(bit->set_n.out == !(enable && value));
    assert(bit->reset_n.out == !(enable && !value));
    assert(bit->first_not_q == !(bit->reset_n.out && old));
    assert(bit->q.out == value && bit->not_q.out == !value);
    assert(bit->q.b == bit->not_q.out && bit->not_q.b == bit->q.out);
}

static void check_flag_phases(const MensFlag *low, const MensFlag *high, bool old, bool value)
{
    check_flag(&low->front, old, true, value);
    check_flag(&low->output, old, false, old);
    check_flag(&high->front, value, false, value);
    check_flag(&high->output, old, true, value);
}

static void compare(Mens *m, struct imago *ref, bool log)
{
    uint8_t prior[256];
    if (ref->work)
        memcpy(prior, ref->work, ref->work_size < sizeof prior ? ref->work_size : sizeof prior);
    size_t pc = ref->address;
    uint8_t reg = ref->reg;
    bool fetched = !ref->halted && ref->memory && pc % 2 == 0 && pc < ref->size && ref->size - pc >= 2;
    bool waiting = ref->waiting, ready = ref->input_ready, halted = ref->halted;
    bool input = fetched && ref->memory[pc] == 5 && ref->memory[pc + 1] == 0;
    struct instruction ins = {11, 12};
    assert(imago_fetch(ref, &ins) == fetched);
    if (!fetched)
        assert(ins.opcode == 11 && ins.value == 12);
    MensSignals s;
    bool done = mens_step(m, &s);
    if (pc >= 254 && log)
        printf("start=%zu fetch=%d bytes=%02X %02X gates=%zu\n", pc, s.fetch,
               (unsigned)s.opcode.value, (unsigned)s.operand.value, mens_gates(&s));
    // 配列の長さに関係なく、最初の3ゲートは接続と停止だけを見る。
    assert(s.gates[2].out == (ref->memory && !halted));
    if ((pc >= 255 && log) || !ref->size || !ref->memory || halted)
        printf("active=%d aligned=%d below_size=%d fetch=%d enable=%d%d\n",
               s.gates[2].out, s.aligned, s.below_size, s.fetch,
               s.opcode.bits[0].set_n.b, s.operand.bits[0].set_n.b);
    assert(s.gates[3].a == (pc & 1) && s.gates[3].b == (pc & 1));
    assert(s.gates[3].out == s.aligned && s.aligned == !(pc & 1));
    assert(s.opcode_address == pc && s.operand_address == (pc | 1));
    assert(s.sequential == pc + 2);
    assert(s.below_size == ((pc | 1) < ref->size));
    const NexusGate *limit = s.gates + 4 + 5 * (sizeof pc * 8 - 1);
    for (size_t bit = 1; bit < sizeof pc * 8; ++bit) {
        const NexusGate *g = &s.gates[4 + 5 * (bit - 1)];
        assert(g[3].out == ((s.sequential >> bit) & 1));
        size_t low = SIZE_MAX >> (sizeof pc * 8 - 1 - bit);
        bool borrow = ((pc | 1) & low) < (ref->size & low);
        assert(limit[6 * bit - 1].out == borrow);
    }
    assert(limit[6 * (sizeof pc * 8 - 1) + 3].out == fetched);
    for (unsigned bit = 0; bit < 8; ++bit) {
        check_flag(&s.opcode.bits[bit], false, fetched, fetched && ((ref->memory[pc] >> bit) & 1));
        check_flag(&s.operand.bits[bit], false, fetched, fetched && ((ref->memory[pc + 1] >> bit) & 1));
    }
    if (pc >= 254 && log)
        printf("row=%zu aligned=%d sequential=%zu\n", s.row, s.aligned, s.sequential);
    struct imago_trace trace = {42, 44, {1, 7}, 3, 7, true, true};
    assert(done == imago_step(ref, &trace));
    check_flag_phases(&s.low.waiting, &s.high.waiting, waiting, ref->waiting);
    check_flag_phases(&s.low.input_ready, &s.high.input_ready, ready, ref->input_ready);
    assert(s.read == (input && ready));
    check_flag_phases(&s.low.halted, &s.high.halted, halted, ref->halted);
    assert(s.halt_request == (!halted && ref->halted));
    assert(s.halted.q.out == ref->halted);
    if (log && (input || ref->halted))
        printf("pc=%zu fetch=%d read=%d halt_enable=%d q=%d%d%d\n", pc, s.fetch,
               s.read, s.halt_request, s.high.waiting.output.q.out,
               s.high.input_ready.output.q.out, s.halted.q.out);
    assert(m->address == ref->address && m->reg == ref->reg);
    for (unsigned i = 0; i < 8; ++i) {
        bool old = (reg >> i) & 1;
        bool expected = (ref->reg >> i) & 1;
        check_flag(&s.low.acc_front.bits[i], old, true, expected);
        check_flag(&s.low.acc.bits[i], old, false, old);
        check_flag(&s.high.acc_front.bits[i], expected, false, expected);
        check_flag(&s.high.acc.bits[i], old, true, expected);
    }
    assert(s.low.load.out == fetched && !s.high.load.out);
    assert(s.low.front == ref->address && s.low.output == pc);
    assert(s.high.front == ref->address && s.high.output == ref->address);
    for (size_t i = 0; i < sizeof pc * 8; ++i) {
        bool old = (pc >> i) & 1;
        bool expected = (ref->address >> i) & 1;
        size_t b = i / 8, k = i % 8;
        check_flag(&s.low.input_stage[b].bits[k], old, true, expected);
        check_flag(&s.low.address[b].bits[k], old, false, old);
        check_flag(&s.high.input_stage[b].bits[k], expected, false, expected);
        check_flag(&s.high.address[b].bits[k], old, true, expected);
    }
    size_t rows = ref->memory ? ref->size / 2 : 0;
    size_t levels = 0;
    for (size_t n = rows; n > 1; n = (n + 1) / 2)
        ++levels;
    assert(s.levels == levels);
    size_t supply = levels + (rows ? rows - 1 : 0) * 48;
    assert(mens_gates(&s) == s.count + supply + 3 + 72 + 6 * 4 + 32 * (4 + 2 * s.cells + 2 * sizeof pc));
    if (pc == 254 || (log && m->waiting) || (!fetched && m->halted)) {
        const MemoriaCell *bit = &s.high.address[1].bits[0];
        printf("pc=%zu->%zu done=%d bit8 set_n=%d reset_n=%d q=%d\n",
               pc, m->address, done, bit->set_n.out, bit->reset_n.out, bit->q.out);
    }
    assert(m->waiting == ref->waiting && m->halted == ref->halted);
    assert(m->input_ready == ref->input_ready && s.fetch == fetched);
    if (ref->work)
        assert(memcmp(m->work, ref->work, ref->work_size) == 0);
    if (ref->output) {
        rewind(ref->output);
        rewind(m->output);
        int ch;
        do {
            ch = fgetc(ref->output);
            assert(ch == fgetc(m->output));
        } while (ch != EOF);
        assert(!ferror(ref->output) && !ferror(m->output));
    }
    ++steps;
    assert(s.cells == (!ref->work ? 0 : ref->work_size < 256 ? ref->work_size : 256));
    for (size_t i = 0; i < s.count; ++i) {
        NexusGate g = s.gates[i];
        assert(g.out == !(g.a && g.b));
    }
    if (!fetched) {
        assert(m->address == pc && m->reg == reg && m->halted == halted);
        assert(m->waiting == waiting && m->input_ready == ready);
        assert(trace.address == 42 && trace.next_address == 44);
        assert(trace.ins.opcode == 1 && trace.ins.value == 7);
        assert(trace.reg == 3 && trace.next_reg == 7 && trace.displayed && trace.halted);
        assert(!done && !s.write && !s.store && !s.take);
        for (unsigned i = 1; i <= 9; ++i)
            assert(!s.decode[i]);
        return;
    }
    unsigned op = ref->memory[pc], value = ref->memory[pc + 1];
    assert(s.opcode.value == op && s.operand.value == value);
    assert(s.opcode.bits[0].q.out == ((op & 1) != 0));
    assert(s.operand.bits[7].q.out == (value >= 128));
    for (unsigned i = 1; i <= 9; ++i)
        assert(s.decode[i] == (op == i));
    assert(s.zero == (reg == 0));
    assert(s.add.sum == (uint8_t)(reg + value));
    assert(s.add.bits[7].carry.out == (reg + value > 255));
    // 偶数番地の2バイト目は最下位が1。第1桁から借りを追う。
    const NexusGate *target = limit + 6 * (sizeof pc * 8 - 1) + 4;
    for (size_t bit = 1; bit < sizeof pc * 8; ++bit) {
        size_t mask = SIZE_MAX >> (sizeof pc * 8 - 1 - bit);
        bool borrow = ((value | 1u) & mask) < (ref->size & mask);
        const NexusGate *size_n = &limit[6 * bit - 4];
        assert(size_n->out == !((ref->size >> bit) & 1));
        if (bit < 8) {
            assert(target[0].a == s.operand.bits[bit].not_q.out);
            assert(target[1].a == s.operand.bits[bit].q.out);
            assert(target[1].b == size_n->out);
            target += 4;
        } else {
            assert(target[1].a == size_n->out);
            target += 2;
        }
        assert(target[-1].out == borrow);
    }
    assert(target[0].a == s.operand.bits[0].not_q.out && target[0].b == target[-1].out);
    assert(target[1].out == s.target_valid);
    // 分岐先の検査に続く共通4桁と、各命令の下位4桁を追う。
    const NexusGate *decode = target + 2;
    bool enabled = s.fetch;
    for (unsigned bit = 4; bit < 8; ++bit, decode += 2) {
        assert(decode[0].a == enabled && decode[0].b == s.opcode.bits[bit].not_q.out);
        assert(decode[1].a == decode[0].out && decode[1].b == decode[0].out);
        enabled = decode[1].out;
    }
    assert(enabled == (op < 16));
    for (unsigned i = 1; i <= 9; ++i) {
        bool match = enabled;
        for (unsigned bit = 0; bit < 4; ++bit, decode += 2) {
            assert(decode[0].a == match && decode[0].b == (((op ^ i) & (1u << bit)) == 0));
            assert(decode[1].a == decode[0].out && decode[1].b == decode[0].out);
            match = decode[1].out;
        }
        assert(match == s.decode[i]);
        decode += 3; // 既知の命令かを求める論理和
    }
    if (op == 0 || op > 9)
        assert(!done && m->halted && m->address == pc && m->reg == reg);
    assert(s.target_valid == (!(value & 1) && value + 2 <= ref->size));
    assert(s.take == (done && (op == 8 || (op == 7 && !reg))));
    assert(s.write == (done && (op == 1 || op == 2 || op == 5)));
    assert(s.store == (done && op == 9));
    if (op == 9 && !done) {
        assert(trace.address == 42 && trace.next_address == 44);
        assert(trace.ins.opcode == 1 && trace.ins.value == 7);
        assert(trace.reg == 3 && trace.next_reg == 7 && trace.displayed && trace.halted);
    }
    // 16番地の先頭でだけ上位4桁を読み、同じ出力から各番地をたどる。
    const NexusGate *g = s.gates + s.work_start;
    bool any = false, upper = false;
    for (unsigned i = 0; i < s.cells; ++i) {
        if (i % 16 == 0) {
            upper = s.decode[9];
            for (unsigned bit = 4; bit < 8; ++bit, g += 2) {
                assert(g[0].a == upper && g[0].b == (((value ^ i) & (1u << bit)) == 0));
                assert(g[1].a == g[0].out && g[1].b == g[0].out);
                upper = g[1].out;
            }
        }
        bool match = upper;
        for (unsigned bit = 0; bit < 4; ++bit, g += 2) {
            const MemoriaCell *cell = &s.operand.bits[bit];
            assert(g[0].a == match);
            assert(g[0].b == ((i & (1u << bit)) ? cell->q.out : cell->not_q.out));
            assert(g[1].a == g[0].out && g[1].b == g[0].out);
            match = g[1].out;
        }
        assert(match == s.select[i] && g[-2].out == s.select_n[i]);
        any |= match;
    }
    for (size_t span = 1; span < s.cells; span *= 2) {
        for (size_t i = 0; i + span < s.cells; i += 2 * span) {
            assert(g->a == !(op == 9 && value >= i && value < i + span));
            assert(g->b == !(op == 9 && value >= i + span && value < i + 2 * span && value < s.cells));
            ++g;
            if (span * 2 < s.cells) {
                assert(g->a == g[-1].out && g->b == g[-1].out);
                ++g;
            }
        }
    }
    assert(s.store == any);
    if (s.cells)
        assert(g[-1].out == s.store);
    assert(s.read == (done && op == 5));
    assert(s.display == (done && op == 3));
    assert(s.emit == (done && op == 6));
    assert(s.acc.value == ref->reg);
    for (size_t i = 0; i < s.cells; ++i) {
        assert(s.select[i] == (s.store && i == value));
        assert(s.select_n[i] == !s.select[i]);
        assert(s.work_low[i].value == prior[i] && s.work_front[i].value == ref->work[i]);
        assert(s.work_high_front[i].value == ref->work[i] && s.work[i].value == ref->work[i]);
        for (unsigned bit = 0; bit < 8; ++bit) {
            bool old = (prior[i] & (1u << bit)) != 0;
            bool next = (ref->work[i] & (1u << bit)) != 0;
            check_flag(&s.work_front[i].bits[bit], old, true, next);
            check_flag(&s.work_low[i].bits[bit], old, false, old);
            check_flag(&s.work_high_front[i].bits[bit], next, false, next);
            check_flag(&s.work[i].bits[bit], old, true, next);
        }
    }
    if (done) {
        assert(trace.ins.opcode == s.opcode.value && trace.ins.value == s.operand.value);
        assert(trace.displayed == s.display && trace.next_address == m->address);
        seen |= 1u << op;
    }
    if (log)
        printf("%zu %02X %02X -> %zu reg=%u wait=%d take=%d store=%d halt=%d gates=%zu\n",
               pc, op, value, m->address, (unsigned)m->reg, m->waiting, s.take,
               s.store, m->halted, mens_gates(&s));
}

static void check_stores(void)
{
    const size_t sizes[] = {0, 1, 3, 4, 255, 256, 257};
    for (size_t i = 0; i <= sizeof sizes / sizeof sizes[0]; ++i) {
        bool connected = i != 0;
        size_t size = connected ? sizes[i - 1] : 4;
        for (unsigned v = 0; v < 256; ++v) {
            uint8_t code[] = {9, (uint8_t)v};
            uint8_t a[257] = {0}, b[257] = {0};
            Mens m = {.memory=code, .size=sizeof code, .reg=42, .waiting=true,
                      .input_ready=true, .work=connected ? a : NULL, .work_size=size};
            struct imago r = imago_load(code, sizeof code);
            r.output = NULL;
            r.reg = m.reg;
            r.waiting = r.input_ready = true;
            r.work = connected ? b : NULL;
            r.work_size = size;
            compare(&m, &r, false);
            bool valid = connected && v < size;
            assert(m.address == (valid ? 2 : 0) && m.reg == 42);
            assert(m.waiting && m.input_ready && !m.halted);
            for (unsigned j = 0; j < sizeof a; ++j)
                assert(a[j] == (valid && j == v ? 42 : 0));
            if ((size == 4 && (v == 3 || v == 4)) || (size == 256 && (v == 15 || v == 16)))
                printf("connected=%d size=%zu value=%u next=%zu work=%u\n",
                       connected, size, v, m.address, (unsigned)a[v]);
        }
    }
}

static void check_branches(void)
{
    uint8_t code[512] = {0};
    const size_t lengths[] = {4, 5, 255, 256, 512};
    for (size_t i = 0; i < sizeof lengths / sizeof lengths[0]; ++i) {
        size_t size = lengths[i];
        for (unsigned mode = 0; mode < 3; ++mode) {
            code[2] = mode == 2 ? 8 : 7;
            for (unsigned target = 0; target < 256; ++target) {
                code[3] = (uint8_t)target;
                Mens m = {.memory=code, .size=size, .address=2, .reg=mode == 1,
                          .waiting=true, .input_ready=true};
                struct imago r = imago_load(code, size);
                r.address = m.address;
                r.reg = m.reg;
                r.waiting = r.input_ready = true;
                r.output = NULL;
                compare(&m, &r, false);
                bool valid = target % 2 == 0 && target + 2 <= size;
                assert(m.address == (valid ? (mode == 1 ? 4 : target) : 2));
                assert(m.waiting && m.input_ready && !m.halted && m.reg == (mode == 1));
                if (target == 254 && (size == 255 || size == 256))
                    printf("size=%zu op=%u reg=%u target=%u next=%zu\n",
                           size, (unsigned)code[2], (unsigned)m.reg, target, m.address);
            }
        }
    }
}

static void check_selection(void)
{
    const size_t width = sizeof(size_t) * 8;
    for (unsigned i = 0; i < 4; ++i) {
        bool take = (i & 1) != 0, done = (i & 2) != 0;
        MensSignals s = {.take = take};
        s.operand.value = 42;
        mens_fetch_addresses(&s, 254);
        size_t next = mens_address_input(&s, done);
        assert(next == (done ? (take ? 42 : 256) : 254));
        size_t address = s.count;
        s.count = 0;
        uint8_t data = mens_bus_select(&s, take, 0x55, 0xaa);
        assert(data == (take ? 0x55 : 0xaa));
        if (!i)
            printf("address=%zu bus=%zu\n", address, s.count);
        // 分岐先と順次番地を選び、未完了なら現在の番地を選び直す。
        assert(address == 1 + 5 * (width - 1) + 1 + 3 * 8 + 2 * (width - 8)
                          + 1 + 3 * width);
        assert(s.count == 1 + 3 * 8);
        assert(s.gates[0].a == take && s.gates[0].b == take);
        for (unsigned bit = 0; bit < 8; ++bit) {
            const NexusGate *g = &s.gates[1 + 3 * bit];
            assert(g[0].a == take && g[1].a == s.gates[0].out);
            assert(g[2].a == g[0].out && g[2].b == g[1].out);
            assert(g[2].out == ((data >> bit) & 1));
        }
    }
}

static void check_instruction_hold(void)
{
    const uint8_t code[] = {[254]=1, 0xA5, 2, 0x5A};
    Mens m = {.memory=code, .size=sizeof code, .address=254};
    MensSignals first;
    bool done = mens_step(&m, &first);
    assert(done && m.address == 256 && m.reg == 0xA5);
    assert(first.opcode.value == 1 && first.operand.value == 0xA5);

    // 番地更新後、読み出し許可を落として前の出力だけを戻す。
    MensSignals s = {.opcode_address=m.address, .opcode=first.opcode, .operand=first.operand};
    mens_instruction(&s, &m);
    printf("hold pc=%zu enable=%d q=%02X%02X\n", m.address, s.opcode.bits[0].set_n.b,
           (unsigned)s.opcode.value, (unsigned)s.operand.value);
    assert(s.opcode.value == 1 && s.operand.value == 0xA5);

    // 行選択の出力を固定し、両ラッチの許可だけを変える。
    uint16_t word = mens_rows(&s, code, 0, s.rows, s.levels);
    assert(s.row == 128 && word == 0x025A);
    MensSignals feedback = first;
    feedback.count = 0;
    mens_fetch_addresses(&feedback, m.address);
    MensPhase high = first.high;
    mens_latch_instruction(&feedback, word, high.load.out);
    size_t data_in = mens_address_input(&feedback, true);
    mens_address_phase(&high, first.high.front, m.address, data_in);
    size_t held = high.output;
    printf("edge input=%04X load=%d q=%02X%02X candidate=%zu pc=%zu\n",
           (unsigned)word, feedback.opcode.bits[0].set_n.b,
           (unsigned)feedback.opcode.value, (unsigned)feedback.operand.value,
           feedback.sequential, held);
    assert(held == 256);
    assert(high.front == 256 && data_in == 258);
    assert(feedback.opcode.value == 1 && feedback.operand.value == 0xA5);
    MensPhase low = mens_clock(false, feedback.fetch);
    mens_latch_instruction(&feedback, word, low.load.out);
    mens_address_phase(&low, high.front, high.output, data_in);
    assert(low.front == 258 && low.output == 256);
    assert(feedback.opcode.value == 2 && feedback.operand.value == 0x5A);
    // 低い間に更新を取り消した場合は、次の立ち上がりでも進まない。
    MensPhase cancelled = low, blocked = high;
    mens_address_phase(&cancelled, low.front, low.output, mens_address_input(&feedback, false));
    mens_address_phase(&blocked, cancelled.front, cancelled.output, data_in);
    assert(cancelled.front == 256 && blocked.output == 256);

    mens_address_phase(&high, low.front, low.output, data_in);
    assert(high.front == 258 && high.output == 258);
    printf("edge falling=%zu/%zu load=%d q=%02X%02X rising=%zu/%zu load=%d\n",
           low.front, low.output, low.load.out, (unsigned)feedback.opcode.value,
           (unsigned)feedback.operand.value, high.front, high.output, high.load.out);

    for (unsigned load = 0; load < 2; ++load) {
        mens_latch_instruction(&s, word, load != 0);
        printf("hold input=%04X enable=%d q=%02X%02X\n", (unsigned)word,
               s.opcode.bits[0].set_n.b, (unsigned)s.opcode.value, (unsigned)s.operand.value);
        assert(s.opcode.value == code[load ? 256 : 254]);
        assert(s.operand.value == code[load ? 257 : 255]);
        for (unsigned i = 0; i < 16; ++i) {
            const MemoriaCell *bit = i < 8 ? &s.operand.bits[i] : &s.opcode.bits[i - 8];
            bool old = (0x01A5u >> i) & 1u;
            bool data = ((unsigned)word >> i) & 1u;
            assert(bit->set_n.a == data);
            check_flag(bit, old, load != 0, load ? data : old);
        }
    }
    done = mens_step(&m, &first);
    assert(done && m.address == 258 && m.reg == 0xFF);
    assert(first.opcode.value == s.opcode.value && first.operand.value == s.operand.value);
}

static void check_rows(void)
{
    uint8_t code[261];
    for (size_t i = 0; i < sizeof code; ++i)
        code[i] = (uint8_t)(i * 37 + i / 256);
    for (size_t pc = 0; pc < sizeof code; ++pc) {
        Mens m = {.memory=code, .size=sizeof code, .address=pc};
        MensSignals s;
        mens_step(&m, &s);
        assert(s.fetch == (pc % 2 == 0 && pc < 260));
        if (!s.fetch)
            continue;
        assert(s.row == pc / 2);
        uint16_t word = (uint16_t)((unsigned)code[pc] << 8 | code[pc + 1]);
        for (size_t bit = 0; bit < s.levels; ++bit) {
            const MensRowChoice *p = &s.path[bit];
            assert(p->used == (s.row < 128 || bit == 0 || bit == 7));
            if (!p->used)
                continue;
            bool right = ((s.row >> bit) & 1) != 0;
            assert(s.inverted[bit].a == right && s.inverted[bit].b == right);
            assert(s.inverted[bit].out == !right);
            assert((right ? p->right : p->left) == word);
            assert(p->left_n == (right ? UINT16_MAX : (uint16_t)~word));
            assert(p->right_n == (right ? (uint16_t)~word : UINT16_MAX));
            assert(p->out == word);
        }
        assert(s.opcode.value == code[pc] && s.operand.value == code[pc + 1]);
        if (pc == 256)
            printf("start=%zu row=%zu word=%04X levels=%zu gates=%zu\n",
                   pc, s.row, (unsigned)s.path[7].out, s.levels, mens_gates(&s));
    }
}

static void check_decode(void)
{
    const uint8_t code[] = {9, 3};
    uint8_t work[256] = {0};
    const size_t sizes[] = {0, 4, 256};
    size_t total[3];
    MensSignals s;
    for (unsigned i = 0; i < 3; ++i) {
        Mens m = {.memory=code, .size=sizeof code, .work=work, .work_size=sizes[i]};
        bool done = mens_step(&m, &s);
        assert(done == (sizes[i] > 3));
        total[i] = mens_gates(&s);
        printf("cells=%zu gates=%zu control=%zu\n", sizes[i], total[i], s.count);
    }
    // 上位8個を16番地で共有。各番地は下位8個、入力選択24個と記憶64個。
    for (unsigned i = 1; i < 3; ++i)
        assert(total[i] - total[0] == 8 * ((sizes[i] + 15) / 16)
               + sizes[i] * (8 + 24 + 64) + 2 * (sizes[i] - 1) - 1);
}

static void check_flags(void)
{
    uint8_t code[] = {5,0, 4,0, 1,99};
    Mens m = {.memory=code, .size=sizeof code};
    struct imago r = imago_load(code, sizeof code);
    r.output = NULL;
    compare(&m, &r, true);
    compare(&m, &r, true);
    m.input = r.input = 65;
    m.input_ready = r.input_ready = true;
    compare(&m, &r, true);
    assert(m.reg == 65 && m.address == 2);
    m.input_ready = r.input_ready = true;
    compare(&m, &r, true);
    compare(&m, &r, true);
    assert(m.halted && m.input_ready && m.address == 4 && m.reg == 65);

    code[0] = 0;
    m = (Mens){.memory=code, .size=sizeof code};
    r = imago_load(code, sizeof code);
    r.output = r.errors = NULL;
    compare(&m, &r, true);
    compare(&m, &r, true);
    assert(m.halted && m.address == 0);
}

static void check_acc_feedback(uint8_t reg, uint8_t addend, uint8_t expected)
{
    const uint8_t code[] = {2, addend, 2, addend};
    Mens m = {.memory=code, .size=sizeof code, .reg=reg};
    MensSignals s;
    assert(mens_step(&m, &s) && s.write && m.reg == expected);
    uint8_t candidate = mens_add(m.reg, s.operand.value).sum;
    MensPhase high = s.high;
    uint8_t data = mens_bus_select(&s, s.write, candidate, m.reg);
    mens_acc_phase(&high, high.acc_front.value, m.reg, data);
    uint8_t held = high.acc.value;
    printf("acc first=%u candidate=%u high=%u\n", (unsigned)m.reg,
           (unsigned)candidate, (unsigned)held);
    assert(held == expected && high.acc_front.value == expected);
    assert(s.add.bits[7].carry.out == (reg + addend > 255));

    MensPhase low = mens_clock(false, true);
    mens_acc_phase(&low, high.acc_front.value, held, data);
    assert(low.acc_front.value == candidate && low.acc.value == expected);
    // 低い間に書き込みを取り消すと、前段の候補も消える。
    mens_acc_phase(&low, low.acc_front.value, held, mens_bus_select(&s, false, candidate, held));
    mens_acc_phase(&high, low.acc_front.value, low.acc.value, data);
    assert(high.acc_front.value == expected && high.acc.value == expected);
    assert(mens_step(&m, &s) && m.reg == candidate);
    printf("acc cancelled=%u next=%u\n", (unsigned)high.acc.value, (unsigned)m.reg);
}

static void check_lege_feedback(uint8_t byte)
{
    const uint8_t code[] = {5,0, 5,0};
    Mens m = {.memory=code, .size=sizeof code, .reg=42};
    MensSignals s;
    assert(!mens_step(&m, &s) && m.waiting && m.address == 0 && m.reg == 42);
    m.input = byte;
    m.input_ready = true;
    assert(mens_step(&m, &s) && s.read && s.write && !m.input_ready && !m.waiting);
    assert(m.address == 2 && m.reg == byte);
    // 同じ LEGE のまま未読の出力を戻す。次の命令はまだ読まない。
    MensSelect input = mens_select_lines(&s, s.decode[5]);
    MensInputNext flags = mens_input_next(&s, input, m.waiting, m.input_ready);
    MensFlag w = mens_flag_phase(&s.high, s.high.waiting.front.q.out, m.waiting, flags.wait);
    MensFlag r = mens_flag_phase(&s.high, s.high.input_ready.front.q.out, m.input_ready, flags.ready);
    printf("lege byte=%u clock=%d candidate=%d%d front=%d%d high=%d%d\n",
           (unsigned)byte, s.high.clock_n.a, flags.wait, flags.ready, w.front.q.out, r.front.q.out,
           w.output.q.out, r.output.q.out);
    assert(flags.wait && !flags.ready && !w.front.q.out && !r.front.q.out);
    assert(!w.output.q.out && !r.output.q.out);
    assert(!mens_step(&m, &s) && m.waiting && !m.input_ready && !s.read && !s.write);
    assert(m.address == 2 && m.reg == byte);
    printf("lege next pc=%zu reg=%u wait=%d\n", m.address, (unsigned)m.reg, m.waiting);
}

static void check_stop_feedback(uint8_t op)
{
    const uint8_t code[] = {1,42, op,0, 1,99};
    Mens m = {.memory=code, .size=sizeof code, .address=2, .reg=42};
    MensSignals s;
    bool done = mens_step(&m, &s);
    size_t pc = op == 4 ? 4 : 2;
    assert(done == (op == 4) && s.fetch && m.halted && m.reg == 42);
    assert(m.address == pc && s.low.output == 2 && s.low.front == pc);

    // 各段の出力を読み出し判定に戻す。命令を実行し直さない。
    MensSignals feedback = {0};
    bool size_n[sizeof(size_t) * 8];
    Mens state = m;
    state.address = s.low.output;
    state.halted = s.low.halted.output.q.out;
    mens_fetch_enable(&feedback, &state, size_n);
    bool low_fetch = feedback.fetch;
    assert(!state.halted && low_fetch);
    bool running = mens_fetch_enable(&feedback, &m, size_n);
    assert(!feedback.fetch && feedback.aligned && feedback.below_size);
    MensPhase high = mens_clock(true, feedback.fetch);
    mens_address_phase(&high, s.high.front, s.high.output, mens_address_input(&feedback, false));
    // fetch=0 で停止要求が消えても、停止状態は保持する。
    bool candidate = mens_halt_next(&feedback, running, false);
    assert(candidate);
    MensFlag stop = mens_flag_phase(&high, s.high.halted.front.q.out, m.halted, candidate);
    assert(!high.load.out && stop.front.q.out && stop.output.q.out && high.output == pc);
    printf("stop op=%02X low=%d fetch=%d high=%d fetch=%d pc=%zu\n", (unsigned)op,
           state.halted, low_fetch, stop.output.q.out, feedback.fetch, high.output);
    assert(!mens_step(&m, &s) && !s.fetch && !s.low.load.out && !s.high.load.out);
    assert(m.halted && m.address == pc && m.reg == 42 && !s.write && !s.halt_request);
    printf("stop next fetch=%d pc=%zu reg=%u\n", s.fetch, m.address, (unsigned)m.reg);
}

static void check_scribe(void)
{
    uint8_t code[] = {9,1}, work[] = {17,85};
    Mens m = {.memory=code, .size=2, .work=work, .work_size=2, .reg=170};
    MensSignals s;
    assert(mens_step(&m, &s) && s.select[1] && work[1] == 170 && work[0] == 17);
    assert(s.work_front[1].value == 170 && s.work_low[1].value == 85);
    assert(s.work_low[0].value == 17 && s.work[0].value == 17);
    // 立ち上がり前に選択を取り消した場合は、後段の旧値を選び直す。
    MemoriaStep front, output;
    uint8_t data = mens_choose_byte(&s, (MensSelect){false, true}, 170, s.work_low[1].value);
    mens_byte_phase(&s.low, &front, &output, s.work_front[1].value, s.work_low[1].value, data);
    assert(front.value == 85 && output.value == 85);
    mens_byte_phase(&s.high, &front, &output, front.value, output.value, data);
    uint8_t cancel = output.value;
    // 通常の立ち上がり後、選択したまま入力を変える。
    data = mens_choose_byte(&s, (MensSelect){s.select[1], s.select_n[1]}, 51, work[1]);
    assert(data == 51);
    mens_byte_phase(&s.high, &front, &output, s.work_high_front[1].value, work[1], data);
    printf("scribe low=%u cancel=%u rise=%u held=%u\n", (unsigned)s.work_low[1].value,
           (unsigned)cancel, (unsigned)work[1], (unsigned)output.value);
    assert(cancel == 85 && front.value == 170 && output.value == 170);
    mens_byte_phase(&s.low, &front, &output, front.value, output.value, data);
    assert(front.value == 51 && output.value == 170);
    mens_byte_phase(&s.high, &front, &output, front.value, output.value, data);
    assert(output.value == 51);
}

static void check_flash_gate(NexusGate gate, bool a, bool b)
{
    assert(gate.a == a && gate.b == b && gate.out == !(a && b));
}

static void check_flash_request(void)
{
    const size_t top = SIZE_MAX / 2 + 1;
    const size_t lengths[] = {0, 1, 2, 255, 256, 257, top, top + 1, SIZE_MAX};
    for (size_t i = 0; i < sizeof lengths / sizeof lengths[0]; ++i) {
        for (size_t j = 0; j < sizeof lengths / sizeof lengths[0]; ++j) {
            size_t n = lengths[i], capacity = lengths[j];
            MensFlash f = {.size=capacity, .mode=FLASH_PROGRAM, .initialized=true};
            FlashRequest r = flash_request(&f, n);
            for (unsigned k = 0; k < sizeof(size_t) * 8; ++k) {
                size_t mask = (size_t)1 << k, prefix = mask | (mask - 1);
                check_flash_gate(r.difference[k].gates[0], (n & mask) != 0, (capacity & mask) != 0);
                assert(r.match[k].out == ((n & prefix) == (capacity & prefix)));
                assert(r.common[k].out == ((n & capacity & prefix) != 0));
            }
            assert(r.start.out == (n != 0 && n == capacity));
            if (capacity == 256 && n >= 255 && n <= 257)
                printf("flash request=%zu capacity=%zu match=%d common=%d start=%d\n",
                       n, capacity, r.valid_n.a, r.valid_n.b, r.start.out);
        }
    }

    uint8_t cells[] = {255, 255}, data[] = {1, 2, 3};
    MensFlash f = {.cells=cells, .size=2, .mode=FLASH_PROGRAM, .initialized=true,
                   .scan={7, false, true}};
    assert(!flash_program(&f, NULL, 2));
    f.cells = NULL;
    assert(!flash_program(&f, data, 2));
    f.cells = cells;
    const size_t rejected[] = {0, 1, 3};
    for (size_t i = 0; i < sizeof rejected / sizeof rejected[0]; ++i) {
        assert(!flash_program(&f, data, rejected[i]));
        assert(f.scan.index == 7 && !f.scan.passed && f.scan.done);
        assert(cells[0] == 255 && cells[1] == 255);
    }
    assert(flash_program(&f, data, 2));
    assert(memcmp(cells, data, 2) == 0);
}

static void check_flash_permissions(void)
{
    const FlashMode modes[] = {FLASH_OFF, FLASH_PROGRAM, FLASH_RUN};
    for (size_t i = 0; i < sizeof modes / sizeof modes[0]; ++i) {
        for (int initialized = 0; initialized <= 1; ++initialized) {
            if (modes[i] == FLASH_RUN && !initialized)
                continue; // 初回消去前は実行モードに入れない。
            uint8_t cell = 5, data = 1;
            MensFlash f = {.cells=&cell, .size=1, .initialized=initialized != 0};
            if (modes[i] != FLASH_OFF)
                assert(flash_power_on(&f, modes[i]));
            const bool erase = modes[i] == FLASH_PROGRAM;
            const bool program = erase && initialized;
            FlashPermissions s = flash_permissions(&f);
            bool run = modes[i] == FLASH_RUN;
            check_flash_gate(s.not_run, run, run);
            check_flash_gate(s.erase_n, modes[i] != FLASH_OFF, !run);
            check_flash_gate(s.erase, !erase, !erase);
            check_flash_gate(s.program_n, erase, initialized != 0);
            check_flash_gate(s.program, !program, !program);
            assert(flash_request(&f, 1).start.out == program);
            assert(flash_program(&f, &data, 1) == program);
            assert(cell == (program ? 1 : 5));
            assert(flash_erase(&f) == erase);
            assert(cell == (erase ? 255 : 5));
            assert(f.initialized == (initialized || erase));
            printf("flash mode=%zu initialized=%d erase=%d program=%d cell=%02X\n",
                   i, initialized, s.erase.out, s.program.out, (unsigned)cell);
        }
    }
}

static void check_flash_erase(void)
{
    uint8_t cells[256], data[256], erased[256];
    MensFlash f = {.cells=cells, .size=sizeof cells};
    for (unsigned i = 0; i < sizeof data; ++i)
        data[i] = (uint8_t)i;
    memset(erased, 255, sizeof erased);
    assert(!flash_erase(&f) && !f.initialized);
    assert(flash_power_on(&f, FLASH_PROGRAM));
    assert(flash_erase(&f) && f.initialized);
    assert(memcmp(cells, erased, sizeof cells) == 0);
    assert(flash_program(&f, data, sizeof data));
    flash_power_off(&f);
    const FlashMode modes[] = {FLASH_OFF, FLASH_RUN, FLASH_PROGRAM};
    for (size_t m = 0; m < 3; ++m) {
        if (modes[m] != FLASH_OFF)
            assert(flash_power_on(&f, modes[m]));
        bool erase = modes[m] == FLASH_PROGRAM;
        FlashPermissions p = flash_permissions(&f);
        for (unsigned i = 0; i < sizeof cells; ++i) {
            FlashErase e = flash_erase_byte(&p, cells[i]);
            for (unsigned bit = 0; bit < 8; ++bit) {
                bool held = (i & (1u << bit)) != 0;
                check_flash_gate(e.not_held[bit], held, held);
                check_flash_gate(e.out[bit], !held, !erase);
            }
            assert(e.value == (erase ? 255 : i));
        }
        assert(flash_erase(&f) == erase && f.initialized);
        assert(memcmp(cells, erase ? erased : data, sizeof cells) == 0);
        printf("flash erase=%d mode=%d bytes=%zu cell85=%02X\n",
               erase, modes[m], sizeof cells, (unsigned)cells[85]);
        if (erase) {
            memset(data, 0xa5, sizeof data);
            assert(flash_program(&f, data, sizeof data));
        }
        flash_power_off(&f);
    }
    assert(flash_power_on(&f, FLASH_RUN));
    assert(memcmp(f.cpu.memory, data, sizeof cells) == 0);
}

static void check_flash_transition(void)
{
    unsigned accepted = 0, rejected = 0;
    FlashScan accept = flash_scan((FlashState){0, true, false}, false, 1, false);
    FlashScan reject = flash_scan((FlashState){0, true, false}, true, 1, false);
    for (unsigned old = 0; old < 256; ++old) {
        for (unsigned next = 0; next < 256; ++next) {
            uint8_t cell = (uint8_t)old, data = (uint8_t)next;
            MensFlash f = {.cells=&cell, .size=1, .mode=FLASH_PROGRAM, .initialized=true};
            FlashTransition s = flash_transition(cell, data);
            unsigned rises = next & ~old;
            for (unsigned i = 0; i < 8; ++i) {
                unsigned mask = 1u << i;
                bool held = (old & mask) != 0;
                check_flash_gate(s.not_held[i], held, held);
                check_flash_gate(s.safe[i], !held, (next & mask) != 0);
            }
            for (unsigned i = 0; i < 4; ++i) {
                unsigned shift = 2 * i;
                check_flash_gate(s.pair_n[i], !(rises & (1u << shift)), !(rises & (2u << shift)));
                bool bad = (rises & (3u << shift)) != 0;
                check_flash_gate(s.pair[i], bad, bad);
            }
            for (unsigned i = 0; i < 2; ++i) {
                unsigned shift = 4 * i;
                check_flash_gate(s.half_n[i], !(rises & (3u << shift)), !(rises & (12u << shift)));
                bool bad = (rises & (15u << shift)) != 0;
                check_flash_gate(s.half[i], bad, bad);
            }
            check_flash_gate(s.needs_erase, !(rises & 15), !(rises & 240));
            bool allowed = (old & next) == next;
            assert(s.needs_erase.out == !allowed);
            FlashTransfer t = flash_transfer(allowed ? &accept : &reject, cell, data);
            for (unsigned i = 0; i < 8; ++i) {
                unsigned mask = 1u << i;
                check_flash_gate(t.keep_n[i], !allowed, (old & mask) != 0);
                check_flash_gate(t.take_n[i], allowed, (next & mask) != 0);
                check_flash_gate(t.out[i], t.keep_n[i].out, t.take_n[i].out);
            }
            assert(t.value == (allowed ? next : old));
            assert(flash_program(&f, &data, 1) == allowed);
            assert(cell == (allowed ? next : old));
            if (allowed)
                ++accepted;
            else
                ++rejected;
        }
    }
    printf("flash accepted=%u rejected=%u\n", accepted, rejected);

    uint8_t cells[] = {0xff, 0x00}, data[] = {0x01, 0x80};
    MensFlash f = {.cells=cells, .size=2, .mode=FLASH_PROGRAM, .initialized=true};
    assert(!flash_program(&f, data, sizeof data));
    assert(cells[0] == 0xff && cells[1] == 0);
    assert(flash_erase(&f) && flash_program(&f, data, sizeof data));
    assert(memcmp(cells, data, sizeof data) == 0);
}

static void check_flash_end(size_t index, size_t size)
{
    FlashEnd end = flash_end(index, size);
    size_t next = index + 1;
    assert(end.low.gates[3].out == ((next & 1) == (size & 1)));
    for (unsigned i = 1; i < sizeof(size_t) * 8; ++i) {
        size_t mask = (size_t)1 << i;
        bool carry = (index & (mask - 1)) == mask - 1;
        bool sum = (next & mask) != 0;
        bool different = ((next ^ size) & mask) != 0;
        bool prior = ((next ^ size) & (mask - 1)) == 0;
        const FlashEndBit *bit = &end.upper[i - 1];
        check_flash_gate(bit->sum.gates[0], (index & mask) != 0, carry);
        assert(bit->sum.gates[3].out == sum);
        check_flash_gate(bit->difference.gates[0], sum, (size & mask) != 0);
        assert(bit->difference.gates[3].out == different);
        check_flash_gate(bit->same, different, different);
        check_flash_gate(bit->match_n, prior, !different);
        check_flash_gate(bit->match, !prior || different, !prior || different);
        if (mask <= SIZE_MAX / 2) {
            bool carry_n = !(carry && (index & mask));
            check_flash_gate(end.carry[i - 1], carry_n, carry_n);
        }
    }
    assert(end.last == (next == size));
    assert(end.next == next);
    FlashScan s = flash_scan((FlashState){index, true, false}, false, size, false);
    check_flag_phases(&s.done_low, &s.done_high, false, next == size);
    assert(s.low.front == next && s.low.output == index);
    assert(s.high.front == next && s.high.output == next);
    assert(s.write.out == (next == size));
    if (next < size) {
        FlashEnd feedback = flash_end(s.high.output, size);
        MensPhase held = s.high;
        mens_address_phase(&held, s.high.front, s.high.output, feedback.next);
        assert(feedback.next == next + 1);
        assert(held.front == next && held.output == next);
        if (index == 255 && size == 257)
            printf("flash low=%zu/%zu rise=%zu/%zu candidate=%zu held=%zu/%zu\n",
                   s.low.front, s.low.output, s.high.front, s.high.output,
                   feedback.next, held.front, held.output);
    }
}

static void check_flash_start(void)
{
    // 次の候補が全桁1でも、開始時に配列は読まない。
    FlashScan reset = flash_scan((FlashState){SIZE_MAX - 1, false, true}, true, SIZE_MAX, true);
    assert(reset.low.output == SIZE_MAX - 1 && reset.low.front == 0 && reset.high.output == 0);
    check_flag_phases(&reset.pass_low, &reset.pass_high, false, true);
    check_flag_phases(&reset.done_low, &reset.done_high, true, false);
    assert(!reset.write.out);

    uint8_t cell = 0xfe;
    MensFlash f = {.cells=&cell, .size=1, .mode=FLASH_PROGRAM, .initialized=true};
    const uint8_t requests[] = {0xfc, 0xfd, 0xf8};
    for (unsigned i = 0; i < sizeof requests; ++i) {
        FlashState old = f.scan;
        FlashScan s = flash_scan(old, false, 1, flash_permissions(&f).program.out);
        check_flash_gate(s.start_n, true, true);
        check_flash_gate(s.done_n, true, false);
        check_flash_gate(s.index_n[0], old.index == 0, false);
        assert(s.low.front == 0 && s.low.output == old.index);
        assert(s.high.front == 0 && s.high.output == 0);
        check_flag_phases(&s.pass_low, &s.pass_high, old.passed, true);
        check_flag_phases(&s.done_low, &s.done_high, old.done, false);
        assert(!s.finish.out && !s.write.out);
        bool ok = flash_program(&f, &requests[i], 1);
        assert(ok == (i != 1) && cell == (i == 2 ? 0xf8 : 0xfc));
        assert(f.scan.index == 1 && f.scan.done && f.scan.passed == ok);
        printf("flash start low=%zu/%zu,%d/%d,%d/%d high=%zu,%d,%d write=%d ok=%d cell=%02X\n",
               s.low.front, s.low.output, s.pass_low.front.q.out, s.pass_low.output.q.out,
               s.done_low.front.q.out, s.done_low.output.q.out, s.high.output,
               s.pass_high.output.q.out, s.done_high.output.q.out, s.write.out, ok, cell);
    }
    flash_power_off(&f);
    assert(!f.scan.index && !f.scan.passed && !f.scan.done);
    uint8_t zero = 0;
    assert(!flash_program(&f, &zero, 1) && cell == 0xf8 && !f.scan.done);
    assert(flash_power_on(&f, FLASH_RUN));
    assert(!flash_program(&f, &zero, 1) && cell == 0xf8 && !f.scan.done);
}

static void check_flash_selection(void)
{
    uint8_t cells[257], data[257];
    for (size_t i = 0; i < sizeof cells; ++i) {
        cells[i] = (uint8_t)i;
        data[i] = (uint8_t)(i * 37 + 1 + (i >> 8));
    }
    const size_t sizes[] = {1, 3, 26, 256, 257};
    for (size_t n = 0; n < sizeof sizes / sizeof sizes[0]; ++n) {
        MensFlash f = {.cells=cells, .size=sizes[n]};
        FlashSelection s;
        for (size_t i = 0; i < f.size; ++i) {
            f.scan.index = i;
            assert(flash_select(&s, &f, data, f.size));
            assert(s.held == cells[i] && s.requested == data[i]);
            uint16_t pair = (uint16_t)((unsigned)cells[i] << 8 | data[i]);
            size_t bit = 0;
            for (size_t span = 1; span < f.size; span <<= 1, ++bit) {
                bool right = (i & span) != 0;
                check_flash_gate(s.inverted[bit], right, right);
                MensRowChoice p = s.path[bit];
                assert(p.used == (right || (i / span + 1) * span < f.size));
                if (p.used) {
                    assert((right ? p.right : p.left) == pair && p.out == pair);
                    assert(p.left_n == (right ? UINT16_MAX : (uint16_t)~pair));
                    assert(p.right_n == (right ? (uint16_t)~pair : UINT16_MAX));
                }
            }
            assert(s.levels == bit);
            if (f.size == 257 && i >= 255)
                printf("flash index=%zu pair=%04X low=%d high=%d levels=%zu\n",
                       i, (unsigned)pair, s.path[0].used, s.path[8].used, bit);
        }
        f.scan.done = true;
        assert(!flash_select(&s, &f, data, f.size));
        f.scan = (FlashState){.index=f.size};
        assert(!flash_select(&s, &f, data, f.size));
        f.scan.index = 0;
        assert(!flash_select(&s, &f, data, f.size - 1));
        assert(!flash_select(&s, &f, NULL, f.size));
    }
}

static void check_flash_lengths(void)
{
    for (size_t n = 1; n; n <<= 1) {
        check_flash_end(n - 1, n);
        check_flash_end(n - 1, n + 1);
        check_flash_end(0, n + 1);
    }
    check_flash_end(SIZE_MAX - 1, SIZE_MAX);
    uint8_t cells[257], data[257] = {0};
    for (size_t n = 0; n <= sizeof cells; ++n) {
        MensFlash f = {.cells=cells, .size=n, .mode=FLASH_PROGRAM, .initialized=true};
        memset(cells, 0xfe, sizeof cells);
        assert(!flash_program(&f, NULL, n));
        assert(!flash_program(&f, data, n + 1));
        for (size_t i = 0; i < n; ++i) {
            assert(cells[i] == 0xfe);
            assert(flash_end(i, n).last == (i + 1 == n));
        }
        assert(flash_program(&f, data, n) == (n != 0));
        assert(f.scan.index == n && f.scan.passed == (n != 0) && f.scan.done == (n != 0));
        assert(memcmp(cells, data, n) == 0);
        if (n < sizeof cells)
            assert(cells[n] == 0xfe);
    }
}

static void check_flash_scan(void)
{
    for (unsigned faults = 0; faults < 8; ++faults) {
        uint8_t cells[] = {0xfe, 0xfe, 0xfe}, data[3];
        MensFlash f = {.cells=cells, .size=3, .mode=FLASH_PROGRAM, .initialized=true};
        bool passed = flash_permissions(&f).program.out;
        for (unsigned i = 0; i < 3; ++i) {
            bool bad = (faults & (1u << i)) != 0;
            data[i] = bad ? 1 : 0;
            FlashTransition byte = flash_transition(cells[i], data[i]);
            FlashScan s = flash_scan((FlashState){i, passed, false}, byte.needs_erase.out, 3, false);
            check_flag_phases(&s.done_low, &s.done_high, false, i == 2);
            check_flash_gate(s.done, true, i != 2);
            if (i == 2) {
                bool active = s.done_high.output.not_q.out;
                assert(!active);
                for (unsigned j = 0; j < 3; ++j) {
                    FlashTransfer t = flash_transfer(&s, cells[j], data[j]);
                    assert(t.value == (faults ? cells[j] : data[j]));
                    if (j == 0 && (faults == 0 || faults == 2 || faults == 4))
                        printf("flash faults=%u write=%d first=%02X->%02X\n",
                               faults, s.write.out, cells[j], t.value);
                }
                // 末尾の入力を再び与えても、次の要求までは書き込まない。
                FlashScan idle = flash_scan((FlashState){i, true, !active}, false, 3, false);
                assert(idle.done_high.output.q.out && !idle.write.out);
                MensFlag held = mens_flag_phase(&s.high, s.done_high.front.q.out,
                                                 s.done_high.output.q.out, false);
                assert(held.front.q.out && held.output.q.out);
                if (faults == 0 || faults == 2 || faults == 4)
                    printf("flash faults=%u done=%d/%d->%d/%d write=%d repeat=%d\n",
                           faults, s.done_low.front.q.out, s.done_low.output.q.out,
                           s.done_high.front.q.out, s.done_high.output.q.out,
                           s.write.out, idle.write.out);
            }
            assert(s.low.output == i && s.high.output == i + 1);
            bool prior = (faults & ((1u << i) - 1)) == 0;
            bool valid = prior && !bad;
            bool write = faults == 0 && i == 2;
            check_flash_gate(s.safe, bad, bad);
            check_flash_gate(s.passed_n, prior, !bad);
            check_flash_gate(s.passed, !valid, true);
            check_flash_gate(s.write_n, valid, i == 2);
            check_flash_gate(s.write, !write, !write);
            check_flag_phases(&s.pass_low, &s.pass_high, prior, valid);
            MensPhase high = mens_clock(true, false);
            MensFlag held = mens_flag_phase(&high, s.pass_high.front.q.out,
                                           s.pass_high.output.q.out, !valid);
            check_flag(&held.front, valid, false, valid);
            check_flag(&held.output, valid, true, valid);
            passed = s.pass_high.output.q.out;
        }
        assert(flash_program(&f, data, sizeof data) == (faults == 0));
        for (unsigned i = 0; i < 3; ++i)
            assert(cells[i] == (faults ? 0xfe : 0));
        memset(data, 0, sizeof data);
        assert(flash_program(&f, data, sizeof data));
        assert(memcmp(cells, data, sizeof data) == 0);
    }
}

static void check_flash(void)
{
    check_flash_start();
    check_flash_selection();
    check_flash_lengths();
    check_flash_scan();
    check_flash_request();
    check_flash_permissions();
    check_flash_erase();
    check_flash_transition();
    // Nucleus と Testa。通常起動では同じ命令列を Interpres で変換する。
    uint8_t source[] = {9,0, 9,1, 9,2, 9,3, 8,10, 5,0, 2,170, 7,20,
                        1,63, 8,22, 1,49, 6,0, 8,10};
    uint8_t cells[sizeof source] = {0}, work[4] = {1,2,3,4};
    MensFlash f = {.cells=cells, .size=sizeof cells};
    Mens *m = &f.cpu;
    MensSignals s;
    assert(!flash_erase(&f) && !flash_program(&f, source, sizeof source));
    assert(!flash_power_on(&f, FLASH_RUN));
    assert(flash_power_on(&f, FLASH_PROGRAM));
    assert(!flash_program(&f, source, sizeof source));
    assert(flash_erase(&f));
    assert(!flash_program(&f, source, sizeof source - 1));
    assert(flash_program(&f, source, sizeof source));
    memset(source, 0, sizeof source);
    flash_power_off(&f);
    assert(!m->memory && !mens_step(m, &s) && !s.fetch);
    assert(flash_power_on(&f, FLASH_RUN));
    m->work = work;
    m->work_size = sizeof work;
    m->reg = 42;
    assert(mens_step(m, &s) && work[0] == 42 && cells[0] == 9);
    assert(!flash_power_on(&f, FLASH_PROGRAM) && !flash_erase(&f));
    assert(!flash_program(&f, source, sizeof source));
    m->input_ready = true;
    flash_power_off(&f);
    assert(!m->memory && !m->work && !m->address && !m->reg && !m->input_ready);
    assert(!work[0] && !work[1] && !work[2] && !work[3]);
    assert(flash_power_on(&f, FLASH_RUN));
    m->address = 11;
    assert(!mens_step(m, &s) && !s.fetch && m->address == 11);
    m->address = 0;
    m->work = work;
    m->work_size = sizeof work;
    m->output = tmpfile();
    assert(m->output);
    const char input[] = "VX";
    size_t n = 0;
    for (unsigned i = 0; i < 21; ++i) {
        if (mens_step(m, &s))
            continue;
        assert(s.fetch && s.row == 5 && s.opcode.value == 5 && !s.operand.value);
        assert(m->waiting && m->address == 10 && !m->input_ready);
        if (n == 2)
            break;
        m->input = (uint8_t)input[n++];
        m->input_ready = true;
    }
    assert(n == 2 && m->waiting && !m->input_ready && m->address == 10);
    rewind(m->output);
    int v = fgetc(m->output), x = fgetc(m->output);
    assert(v == '1' && x == '?' && fgetc(m->output) == EOF);
    fclose(m->output);
    printf("flash size=%zu source=%02X %02X restart=%02X %02X VX=%c%c wait=%zu\n",
           f.size, (unsigned)source[10], (unsigned)source[11],
           (unsigned)s.opcode.value, (unsigned)s.operand.value, v, x, m->address);
    flash_power_off(&f);
    assert(flash_power_on(&f, FLASH_PROGRAM));
    source[10] = 7;
    assert(!flash_program(&f, source, sizeof source) && cells[0] == 9 && cells[10] == 5);
    assert(flash_erase(&f) && cells[10] == 255);
    assert(flash_program(&f, source, sizeof source) && cells[10] == 7);
    source[10] = 3;
    assert(flash_program(&f, source, sizeof source) && cells[10] == 3);
}

int main(void)
{
    check_flash();
    check_scribe();
    check_stop_feedback(4);
    check_stop_feedback(0);
    check_lege_feedback(65);
    check_lege_feedback(0);
    check_acc_feedback(2, 3, 5);
    check_acc_feedback(255, 1, 0);
    check_selection();
    check_flags();
    const uint8_t program[] = {1,2, 2,3, 3,0, 5,0, 7,16, 9,1, 6,0, 8,6, 4,0};
    uint8_t a[4] = {1,2,3,4}, b[4] = {1,2,3,4};
    Mens m = {.memory=program, .size=sizeof program, .work=a, .work_size=4, .output=tmpfile()};
    struct imago r = imago_load(program, sizeof program);
    r.work = b;
    r.work_size = 4;
    r.output = tmpfile();
    r.errors = NULL;
    assert(m.output && r.output);
    unsigned inputs = 0;
    for (unsigned i = 0; i < 20 && !r.halted; ++i) {
        if (r.waiting) {
            m.input = r.input = inputs++ ? 0 : 65;
            m.input_ready = r.input_ready = true;
        }
        compare(&m, &r, true);
    }
    assert(r.halted && inputs == 2 && a[1] == 65 && seen == 0x3fe);
    compare(&m, &r, false);
    rewind(m.output);
    int first = fgetc(m.output), second = fgetc(m.output);
    assert(first == '5' && second == 'A' && fgetc(m.output) == EOF);
    printf("output=%c%c work[1]=%u\n", first, second, (unsigned)a[1]);
    fclose(m.output);
    fclose(r.output);

    uint8_t code[258] = {[254]=1, [255]=255, [256]=2, [257]=1};
    uint8_t x[256] = {0}, y[256] = {0};
    for (unsigned op = 0; op < 256; ++op) {
        code[0] = (uint8_t)op;
        for (unsigned v = 0; v < 256; ++v) {
            code[1] = (uint8_t)v;
            m = (Mens){.memory=code, .size=sizeof code, .reg=255};
            r = imago_load(code, sizeof code);
            r.errors = r.output = NULL;
            r.reg = 255;
            if (op == 9) {
                m.work = x;
                r.work = y;
                m.work_size = r.work_size = sizeof x;
            }
            compare(&m, &r, false);
            if (op == 8 && v == 254) {
                compare(&m, &r, false);
                compare(&m, &r, false);
                compare(&m, &r, false);
            }
        }
    }
    for (unsigned op = 7; op <= 9; ++op) {
        code[0] = (uint8_t)op;
        code[1] = 2;
        m = (Mens){.memory=code, .size=3, .reg=1, .work=a, .work_size=2};
        r = imago_load(code, 3);
        r.output = NULL;
        r.reg = 1;
        r.work = b;
        r.work_size = 2;
        compare(&m, &r, false);
        m.size = r.size = 1;
        compare(&m, &r, false);
    }
    check_rows();
    check_instruction_hold();
    check_decode();
    check_branches();
    check_stores();
    // 最後の完全な行、行をまたぐ奇数開始、末尾の1バイトを比べる。
    const uint8_t edge[257] = {[254]=1, [255]=1, [256]=42};
    const size_t starts[] = {254, 255, 256, 257, SIZE_MAX};
    for (unsigned i = 0; i < sizeof starts / sizeof starts[0]; ++i) {
        m = (Mens){.memory=edge, .size=sizeof edge, .address=starts[i]};
        r = imago_load(edge, sizeof edge);
        r.address = starts[i];
        r.output = NULL;
        compare(&m, &r, true);
    }
    for (unsigned i = 0; i < 3; ++i) {
        const uint8_t *memory = i == 1 ? NULL : edge;
        size_t size = i == 0 ? 0 : sizeof edge;
        m = (Mens){.memory=memory, .size=size, .halted=i == 2};
        r = imago_load(memory, size);
        r.output = NULL;
        r.halted = m.halted;
        compare(&m, &r, false);
    }
    printf("steps=%u completed_mask=%03X\n", steps, seen);
}