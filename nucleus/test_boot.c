#include "nucleus.h"
#include "../imago/imago.h"
#include "../interpres/interpres.h"

#include <assert.h>
#include <string.h>

static void show(const struct imago *m)
{
    printf("番地=%zu 作業メモリ=", m->address);
    for (size_t i = 0; i < m->work_size; ++i) {
        printf(" %02X", m->work[i]);
    }
    putchar('\n');
}

static void test_boot(void)
{
    const char source[] = NUCLEUS_BOOT "LEGE";
    const uint8_t expected[] = {9, 0, 9, 1, 9, 2, 9, 3, 8, 10, 5, 0};
    uint8_t program[sizeof expected];
    size_t n = interpres_assemble(source, sizeof source - 1, program, sizeof program);
    printf("起動: %zu bytes\n", n);
    assert(n == sizeof expected && memcmp(program, expected, n) == 0);
    struct imago m = imago_load(program, n);
    uint8_t work[] = {17, 34, 51, 68};
    uint8_t wanted[] = {17, 34, 51, 68};
    m.work = work;
    m.work_size = sizeof work;
    show(&m);
    struct imago_trace t;
    for (size_t i = 0; i < sizeof work; ++i) {
        assert(imago_step(&m, &t));
        assert(t.ins.opcode == 9 && t.ins.value == i && t.address == 2 * i);
        assert(t.next_address == 2 * i + 2 && m.address == t.next_address);
        assert(t.reg == 0 && t.next_reg == 0 && m.reg == 0);
        wanted[i] = 0;
        assert(memcmp(work, wanted, sizeof work) == 0);
        show(&m);
    }
    assert(imago_step(&m, &t));
    assert(t.address == 8 && t.ins.opcode == 8 && t.ins.value == 10);
    assert(t.next_address == 10 && m.address == 10);
    assert(!imago_step(&m, NULL) && m.waiting && !m.halted && m.address == 10);
    assert(m.reg == 0 && memcmp(work, wanted, sizeof work) == 0);
    assert(memcmp(program, expected, n) == 0);
    printf("SALTA %zu→%zu LEGE 待機=%d 停止=%d\n", t.address, m.address, m.waiting, m.halted);
}

static void test_store(void)
{
    const char source[] = "PONE 165\nSCRIBE 1";
    const uint8_t expected[] = {1, 165, 9, 1};
    uint8_t program[sizeof expected];
    size_t n = interpres_assemble(source, sizeof source - 1, program, sizeof program);
    printf("保存: %zu bytes\n", n);
    assert(n == sizeof expected && memcmp(program, expected, n) == 0);
    struct imago m = imago_load(program, n);
    uint8_t work[] = {17, 34, 51, 68};
    const uint8_t wanted[] = {17, 165, 51, 68};
    m.work = work;
    m.work_size = sizeof work;
    assert(imago_step(&m, NULL) && m.reg == 165);
    show(&m);
    assert(imago_step(&m, NULL) && m.reg == 165 && m.address == 4);
    show(&m);
    imago_reset(&m);
    assert(m.work == work && m.work_size == sizeof work && m.reg == 0);
    assert(memcmp(work, wanted, sizeof work) == 0);
}

static void test_bounds(void)
{
    const char *bad[] = {"SCRIBE", "SCRIBE 256", "SCRIBE -1", "SCRIBE  1"};
    uint8_t program[2];
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        assert(!interpres_assemble(bad[i], strlen(bad[i]), program, sizeof program));
    }
    const char source[] = "SCRIBE 255";
    assert(interpres_assemble(source, sizeof source - 1, program, sizeof program) == 2);
    struct imago m = imago_load(program, sizeof program);
    struct imago_trace trace = {.address = 42};
    uint8_t work[256] = {0};
    m.reg = 255;
    m.work_size = sizeof work;
    assert(!imago_step(&m, &trace));
    m.work = work;
    m.work_size = 255;
    assert(!imago_step(&m, &trace));
    assert(trace.address == 42 && !m.halted && m.address == 0 && m.reg == 255);
    assert(work[255] == 0);
    m.work_size = sizeof work;
    assert(imago_step(&m, NULL) && work[255] == 255);
}

int main(void)
{
    test_boot();
    test_store();
    test_bounds();
    return 0;
}
