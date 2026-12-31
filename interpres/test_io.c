#include "interpres.h"
#include "../imago/imago.h"

#include <assert.h>
#include <string.h>

static const uint8_t expected[] = {5, 0, 7, 8, 6, 0, 8, 0, 4, 0};
static const char source[] = "LEGE\nSALTAZ 8\nEMITTE\nSALTA 0\nSISTE";

static void step(struct imago *m, size_t next, uint8_t value)
{
    struct imago_trace trace;
    size_t address = m->address;
    uint8_t reg = m->reg;
    assert(imago_step(m, &trace));
    assert(trace.address == address && trace.reg == reg);
    assert(trace.next_address == next && trace.next_reg == value);
    assert(m->address == next && m->reg == value && !m->waiting);
    assert(!trace.displayed && trace.halted == m->halted);
    printf("%02X %02X: 番地%zu→%zu レジスタ%u→%u 停止=%d\n",
           trace.ins.opcode, trace.ins.value, address, next, reg, value, m->halted);
}

static void wait_for_input(struct imago *m, uint8_t reg)
{
    struct imago_trace trace = {.next_address = 42};
    assert(!imago_step(m, &trace) && trace.next_address == 42);
    assert(m->waiting && !m->halted && !m->input_ready);
    assert(m->address == 0 && m->reg == reg);
    printf("番地=%zu レジスタ=%u 待機=%d 停止=%d\n",
           m->address, m->reg, m->waiting, m->halted);
}

static void test_echo(void)
{
    uint8_t program[sizeof expected];
    size_t n = interpres_assemble(source, sizeof source - 1, program, sizeof program);
    printf("変換=%zuバイト\n", n);
    assert(n == sizeof expected && memcmp(program, expected, n) == 0);
    struct imago m = imago_load(program, n);
    FILE *out = tmpfile();
    assert(out && !m.waiting && !m.input_ready);
    m.output = out;
    wait_for_input(&m, 0);
    m.input = 65;
    m.input_ready = true;
    step(&m, 2, 65);
    assert(!m.input_ready);
    step(&m, 4, 65);
    assert(ftell(out) == 0);
    step(&m, 6, 65);
    assert(ftell(out) == 1);
    step(&m, 0, 65);
    wait_for_input(&m, 65);
    m.input = 0;
    m.input_ready = true;
    step(&m, 2, 0);
    step(&m, 8, 0);
    step(&m, 10, 0);
    assert(m.halted && !imago_step(&m, NULL));
    rewind(out);
    int byte = fgetc(out);
    assert(byte == 65 && fgetc(out) == EOF && feof(out));
    printf("出力=%02X (1バイト)\n", byte);
    fclose(out);
}

static void test_bytes(void)
{
    const uint8_t bytes[] = {5, 0, 6, 0, 8, 0};
    struct imago m = imago_load(bytes, sizeof bytes);
    FILE *out = tmpfile();
    assert(out);
    m.output = out;
    for (unsigned i = 0; i <= 255; ++i) {
        m.input = (uint8_t)i;
        m.input_ready = true;
        assert(imago_step(&m, NULL) && m.reg == i && !m.input_ready);
        assert(imago_step(&m, NULL) && imago_step(&m, NULL));
        assert(m.address == 0 && m.reg == i);
    }
    wait_for_input(&m, 255);
    imago_reset(&m);
    assert(!m.waiting && !m.input_ready && m.reg == 0 && m.output == out);
    m.input_ready = true;
    imago_reset(&m);
    wait_for_input(&m, 0);
    rewind(out);
    for (int i = 0; i <= 255; ++i) {
        assert(fgetc(out) == i);
    }
    assert(fgetc(out) == EOF && feof(out));
    fclose(out);
}

static void test_bounds(void)
{
    uint8_t program[256] = {8, 254, [254] = 4};
    struct imago m = imago_load(program, sizeof program);
    step(&m, 254, 0);
    step(&m, 256, 0);
    assert(m.halted);

    const char *bad[] = {"SALTA 2", "SALTAZ 1\nSISTE", "SALTA 256", "SALTAZ",
                         "LEGE 0", "EMITTE 0", "SALTA  0"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        assert(!interpres_assemble(bad[i], strlen(bad[i]), program, sizeof program));
    }
    const uint8_t invalid[][3] = {{5, 1}, {6, 1}, {7, 2}, {8, 2}, {7, 1}, {8, 1}, {6, 0}};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        m = imago_load(invalid[i], sizeof invalid[i]);
        m.output = NULL;
        m.reg = 1;
        m.input_ready = true;
        assert(!imago_step(&m, NULL));
        assert(!m.waiting && !m.halted && m.address == 0 && m.reg == 1 && m.input_ready);
    }
}

int main(void)
{
    test_echo();
    test_bytes();
    test_bounds();
    return 0;
}
