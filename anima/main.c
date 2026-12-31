#include "../imago/imago.h"
#include "../interpres/interpres.h"
#include "../nucleus/nucleus.h"
#include "../testa/testa.h"

int main(void)
{
    const char source[] = NUCLEUS_BOOT TESTA_LOOP;
    uint8_t program[256];
    size_t size = interpres_assemble(source, sizeof source - 1, program, sizeof program);
    if (!size) {
        return 1;
    }
    struct imago machine = imago_load(program, size);
    uint8_t work[] = {0x11, 0x22, 0x33, 0x44};
    machine.work = work;
    machine.work_size = sizeof work;

    for (;;) {
        struct imago_trace step;
        while (imago_step(&machine, &step)) {
            if (fprintf(stderr, "%02X %02X: 番地%zu→%zu レジスタ%u→%u\n",
                        (unsigned)step.ins.opcode, (unsigned)step.ins.value,
                        step.address, step.next_address, (unsigned)step.reg,
                        (unsigned)step.next_reg) < 0) {
                return 1;
            }
        }
        if (!machine.waiting || machine.input_ready || machine.halted) {
            return 1;
        }
        if (fprintf(stderr, "入力待ち 番地%zu レジスタ%u\n",
                    machine.address, (unsigned)machine.reg) < 0 || fflush(stderr) != 0) {
            return 1;
        }
        int byte = getchar();
        if (byte == EOF) {
            return ferror(stdin) ? 1 : 0;
        }
        machine.input = (uint8_t)byte;
        machine.input_ready = true;
    }
}
