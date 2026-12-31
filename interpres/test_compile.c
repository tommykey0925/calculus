#include "interpres.h"
#include "../imago/imago.h"

#ifdef NDEBUG
#error "テストには assert が必要です"
#endif
#include <assert.h>
#include <string.h>

static void execute(const char *label, const uint8_t program[8], unsigned expected)
{
    struct imago machine = imago_load(program, 8);
    machine.output = tmpfile();
    assert(machine.output != NULL);
    printf("%s:", label);
    for (size_t i = 0; i < 8; i += 2) {
        struct imago_trace step;
        assert(imago_step(&machine, &step));
        assert(step.address == i && step.next_address == i + 2);
        assert(step.displayed == (i == 4) && step.halted == (i == 6));
        assert(step.next_reg == (i == 0 ? program[1] : expected));
        printf(" %02X %02X", (unsigned)step.ins.opcode, (unsigned)step.ins.value);
    }
    assert(machine.halted && machine.address == 8 && machine.reg == expected);
    assert(!imago_step(&machine, NULL));
    assert(fseek(machine.output, 0, SEEK_SET) == 0);
    char output[5] = {0}, decimal[4];
    int digits = snprintf(decimal, sizeof decimal, "%u", expected);
    assert(digits > 0 && digits < (int)sizeof decimal);
    assert(fread(output, 1, sizeof output, machine.output) == (size_t)digits);
    assert(feof(machine.output) && strcmp(output, decimal) == 0);
    assert(fclose(machine.output) == 0);
    printf(" 出力=%s 停止後の番地=%zu\n", output, machine.address);
}

static void compare(const char *expression, uint8_t left, uint8_t right, unsigned sum)
{
    const uint8_t handwritten[] = {1, left, 2, right, 3, 0, 4, 0};
    uint8_t program[8] = {0};
    execute("手書き", handwritten, sum);
    size_t size = interpres_compile(expression, strlen(expression), program, sizeof program);
    printf("%s: %zuバイト\n", expression, size);
    fflush(stdout);
    assert(size == sizeof handwritten);
    assert(memcmp(program, handwritten, size) == 0);
    execute("生成", program, sum);
}

int main(void)
{
    compare("2+3", 2, 3, 5);
    compare("0+000255", 0, 255, 255);
    compare("255+1", 255, 1, 0);
    compare("255+255", 255, 255, 254);

    uint8_t program[8] = {0};
    program[7] = 42;
    assert(interpres_compile("2+3", 3, program, 7) == 0);
    assert(program[7] == 42);
    const char embedded[] = "2+3\0x";
    assert(interpres_compile(embedded, sizeof embedded - 1, program, 8) == 0);
    const char *invalid[] = {
        "", "2", "+3", "2+", "2++3", "2+3+4", "2-3", "-2+3", "2 + 3", "2+3\n",
        "256+0", "0+256", "42949672960+1", "2+3\nSISTE"
    };
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        assert(interpres_compile(invalid[i], strlen(invalid[i]), program, 8) == 0);
    }
    puts("容量不足、書式違反、範囲外: 拒否");
    return 0;
}
