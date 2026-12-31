#include "imago.h"

int main(void)
{
    const uint8_t program[] = {0x01, 0x02, 0x02, 0x03, 0x03, 0x00, 0x04, 0x00};
    struct imago machine = imago_load(program, sizeof program);
    while (!machine.halted) {
        struct imago_trace step;
        if (!imago_step(&machine, &step)) {
            return 1;
        }
        if (fprintf(stderr, "%02X %02X: 番地%zu→%zu レジスタ%u→%u%s\n",
                    (unsigned)step.ins.opcode, (unsigned)step.ins.value,
                    step.address, step.next_address, (unsigned)step.reg,
                    (unsigned)step.next_reg,
                    step.halted ? " 停止" : step.displayed ? " 表示" : "") < 0) {
            return 1;
        }
    }
    return 0;
}
