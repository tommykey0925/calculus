#include "interpres.h"
#include "../imago/imago.h"

#ifdef NDEBUG
#error "テストには assert が必要です"
#endif
#include <assert.h>
#include <string.h>

static void test_limits(void)
{
    const char source[] = "PONE 0\nADDE 255";
    const uint8_t expected[] = {1, 0, 2, 255};
    uint8_t program[4] = {0};
    assert(interpres_assemble(source, sizeof source - 1, program, 4) == 4);
    assert(memcmp(program, expected, 4) == 0);
    const char crlf[] = "PONE 0\r\nADDE 255\r\n";
    assert(interpres_assemble(crlf, sizeof crlf - 1, program, 4) == 4);
    assert(memcmp(program, expected, 4) == 0);
    program[3] = 42;
    assert(interpres_assemble(source, sizeof source - 1, program, 3) == 0);
    assert(program[3] == 42);
    const char embedded[] = "SISTE\0x";
    assert(interpres_assemble(embedded, sizeof embedded - 1, program, 4) == 0);
    const char *invalid[] = {
        "", "\n", "SISTE\n\n", "pone 2", "ADD 3", "PONE", "ADDE ",
        "PONE  2", "ADDE\t3", "PONE +2", "ADDE -1", "PONE 0x10",
        "MONSTRA 0", "SISTE ", "PONE 2\nADDE 3x", "PONE 256", "ADDE 42949672960"
    };
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        size_t size = interpres_assemble(invalid[i], strlen(invalid[i]), program, 4);
        if (size != 0) {
            fprintf(stderr, "%s: %zuバイトに変換\n", invalid[i], size);
        }
        assert(size == 0);
    }
    puts("0, 255: 変換 / 容量不足、書式違反、範囲外: 拒否");
}

int main(void)
{
    test_limits();
    const char source[] = "PONE 2\nADDE 3\nMONSTRA\nSISTE\n";
    const uint8_t handwritten[] = {0x01, 0x02, 0x02, 0x03, 0x03, 0, 0x04, 0};
    uint8_t program[sizeof handwritten];
    memset(program, 0xff, sizeof program);
    size_t size = interpres_assemble(source, sizeof source - 1, program, sizeof program);
    assert(size == sizeof handwritten);
    assert(memcmp(program, handwritten, size) == 0);
    for (size_t i = 0; i < size; ++i) {
        printf("%02X%c", (unsigned)program[i], i + 1 == size ? '\n' : ' ');
    }

    struct imago machine = imago_load(program, size);
    machine.output = tmpfile();
    assert(machine.output != NULL);
    for (size_t i = 0; i < size; i += 2) {
        struct imago_trace step;
        assert(imago_step(&machine, &step));
        assert(step.displayed == (i == 4));
        printf("番地%zu→%zu レジスタ%u→%u%s\n", step.address, step.next_address,
               (unsigned)step.reg, (unsigned)step.next_reg,
               step.halted ? " 停止" : step.displayed ? " 表示" : "");
    }
    assert(machine.halted && machine.address == size && machine.reg == 5);
    assert(!imago_step(&machine, NULL));
    assert(fseek(machine.output, 0, SEEK_SET) == 0);
    int digit = fgetc(machine.output);
    assert(digit == '5');
    assert(fgetc(machine.output) == EOF && feof(machine.output));
    printf("出力: %c\n", digit);
    assert(fclose(machine.output) == 0);
    return 0;
}
