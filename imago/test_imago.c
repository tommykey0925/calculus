#include "imago.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static const uint8_t program[] = {0x01, 0x02, 0x02, 0x03, 0x03, 0x00, 0x04, 0x00};

static void test_bounds(void)
{
    struct imago machine = imago_load(program, sizeof program);
    struct instruction ins;
    machine.address = 6;
    assert(imago_fetch(&machine, &ins));
    assert(ins.opcode == 4 && ins.value == 0);
    const size_t invalid[] = {1, 7, 8, SIZE_MAX};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        machine.address = invalid[i];
        assert(!imago_fetch(&machine, &ins));
        assert(machine.address == invalid[i]);
        assert(ins.opcode == 4 && ins.value == 0);
    }
    machine = imago_load(NULL, 0);
    assert(!imago_fetch(&machine, &ins));
    puts("奇数開始・末尾・範囲外・空のメモリを確認");
}

static void check_step(struct imago *machine, size_t next, uint8_t result)
{
    struct imago before = *machine;
    struct imago_trace trace;
    assert(imago_step(machine, &trace));
    assert(machine->address == next && machine->reg == result);
    assert(trace.address == before.address && trace.reg == before.reg);
    assert(trace.ins.opcode == before.memory[before.address]);
    assert(trace.ins.value == before.memory[before.address + 1]);
    assert(trace.next_address == next && trace.next_reg == result);
    assert(trace.displayed == (trace.ins.opcode == 3));
    assert(trace.halted == (trace.ins.opcode == 4));
    assert(machine->halted == trace.halted);
    printf("%02X %02X: 番地%zu→%zu レジスタ%u→%u\n",
           trace.ins.opcode, trace.ins.value, trace.address, trace.next_address,
           trace.reg, trace.next_reg);
}

static void test_sum(uint8_t addend, uint8_t sum, const char *expected)
{
    uint8_t bytes[sizeof program];
    memcpy(bytes, program, sizeof bytes);
    bytes[3] = addend;
    struct imago machine = imago_load(bytes, sizeof bytes);
    FILE *output = tmpfile();
    assert(output);
    machine.output = output;
    check_step(&machine, 2, 2);
    check_step(&machine, 4, sum);
    assert(ftell(output) == 0);
    check_step(&machine, 6, sum);
    assert(ftell(output) == (long)strlen(expected));
    check_step(&machine, 8, sum);
    assert(!imago_step(&machine, NULL));
    assert(machine.address == 8 && machine.reg == sum && machine.halted);
    rewind(output);
    char text[4];
    assert(fgets(text, sizeof text, output) && strcmp(text, expected) == 0);
    assert(fgetc(output) == EOF && feof(output));
    printf("2+%u: 表示=%s 停止=%d\n", addend, text, machine.halted);
    fclose(output);
}

static void test_steps(void)
{
    const uint8_t overflow[] = {0x01, 0xFF, 0x02, 0x01, 0x02, 0x07, 0x01, 0x00};
    struct imago machine = imago_load(overflow, sizeof overflow);
    check_step(&machine, 2, 255);
    check_step(&machine, 4, 0);
    check_step(&machine, 6, 7);
    check_step(&machine, 8, 0);

    const uint8_t partial[] = {0x01, 0xFF, 0x02};
    machine = imago_load(partial, sizeof partial);
    assert(imago_step(&machine, NULL));
    struct imago_trace trace = {.next_address = 42};
    assert(!imago_step(&machine, &trace));
    assert(machine.address == 2 && machine.reg == 255);
    assert(trace.next_address == 42);
}

static void test_halt_before_end(void)
{
    const uint8_t bytes[] = {4, 0, 3, 0};
    struct imago machine = imago_load(bytes, sizeof bytes);
    FILE *output = tmpfile();
    assert(output);
    machine.output = output;
    assert(imago_step(&machine, NULL) && machine.halted);
    struct instruction ins = {1, 42};
    struct imago_trace trace = {.next_address = 42};
    assert(!imago_fetch(&machine, &ins));
    assert(ins.opcode == 1 && ins.value == 42);
    assert(!imago_step(&machine, &trace));
    assert(trace.next_address == 42 && ftell(output) == 0);
    assert(machine.address == 2 && machine.reg == 0 && machine.halted);
    printf("停止後: 番地=%zu 停止=%d 出力=%ldバイト\n",
           machine.address, machine.halted, ftell(output));
    imago_reset(&machine);
    assert(!machine.halted && machine.address == 0 && machine.output == output);
    assert(imago_fetch(&machine, &ins) && ins.opcode == 4);
    fclose(output);
}

static void test_unknown(void)
{
    const uint8_t bytes[] = {1, 7, 0, 0, 3, 0};
    struct imago machine = imago_load(bytes, sizeof bytes);
    FILE *output = tmpfile();
    FILE *errors = tmpfile();
    assert(output && errors);
    machine.output = output;
    machine.errors = errors;
    check_step(&machine, 2, 7);
    struct imago_trace trace = {.next_address = 42};
    assert(!imago_step(&machine, &trace));
    printf("番地=%zu レジスタ=%u 停止=%d エラー=%ldバイト\n",
           machine.address, machine.reg, machine.halted, ftell(errors));
    assert(machine.halted && machine.address == 2 && machine.reg == 7);
    assert(trace.next_address == 42);
    struct instruction ins;
    assert(!imago_fetch(&machine, &ins) && !imago_step(&machine, NULL));
    assert(ftell(output) == 0);
    rewind(errors);
    char message[128];
    assert(fgets(message, sizeof message, errors));
    assert(strcmp(message, "番地2: 未知の命令 00\n") == 0);
    assert(fgetc(errors) == EOF && feof(errors));
    fputs(message, stdout);
    imago_reset(&machine);
    assert(!machine.halted && machine.errors == errors);
    assert(imago_step(&machine, NULL) && machine.reg == 7);
    fclose(errors);
    fclose(output);
}

int main(void)
{
    struct imago machine = imago_load(program, sizeof program);
    struct instruction ins;
    assert(machine.address == 0 && machine.reg == 0);
    assert(imago_fetch(&machine, &ins));
    assert(ins.opcode == 1 && ins.value == 2);
    assert(machine.address == 0 && machine.reg == 0);
    printf("番地=%zu 命令=%02X 値=%02X レジスタ=%u\n",
           machine.address, ins.opcode, ins.value, machine.reg);
    machine.reg = 255;
    machine.address = 2;
    assert(imago_fetch(&machine, &ins));
    assert(ins.opcode == 2 && ins.value == 3);
    printf("初期化前: 番地=%zu レジスタ=%u\n", machine.address, machine.reg);
    imago_reset(&machine);
    assert(machine.address == 0 && machine.reg == 0);
    assert(imago_fetch(&machine, &ins));
    assert(ins.opcode == 1 && ins.value == 2);
    printf("初期化後: 番地=%zu レジスタ=%u 命令=%02X 値=%02X\n",
           machine.address, machine.reg, ins.opcode, ins.value);
    test_bounds();
    test_sum(3, 5, "5");
    test_sum(8, 10, "10");
    test_steps();
    test_halt_before_end();
    test_unknown();
    return 0;
}
