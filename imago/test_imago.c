#include "imago.h"

#include <assert.h>
#include <stdio.h>

static const uint8_t program[] = {0x01, 0x02, 0x02, 0x03, 0x03, 0x00, 0x04, 0x00};

static void test_bounds(void)
{
    struct imago machine = imago_load(program, sizeof program);
    struct instruction ins;
    machine.address = 6;
    assert(imago_fetch(&machine, &ins));
    assert(ins.opcode == 4 && ins.value == 0);
    const size_t invalid[] = {7, 8, SIZE_MAX};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        machine.address = invalid[i];
        assert(!imago_fetch(&machine, &ins));
        assert(machine.address == invalid[i]);
        assert(ins.opcode == 4 && ins.value == 0);
    }
    machine = imago_load(NULL, 0);
    assert(!imago_fetch(&machine, &ins));
    puts("末尾・残り1バイト・範囲外・空のメモリを確認");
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
    return 0;
}
