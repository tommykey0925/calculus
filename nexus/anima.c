#include "flash.h"
#include "../interpres/interpres.h"
#include "../nucleus/nucleus.h"
#include "../testa/testa.h"

int main(void)
{
    const char source[] = NUCLEUS_BOOT TESTA_LOOP;
    uint8_t program[256], work[] = {0x11, 0x22, 0x33, 0x44};
    size_t size = interpres_assemble(source, sizeof source - 1, program, sizeof program);
    if (!size)
        return 1;
    uint8_t cells[sizeof program];
    MensFlash flash = {.cells=cells, .size=size};
    if (!flash_power_on(&flash, FLASH_PROGRAM) || !flash_erase(&flash) ||
        !flash_program(&flash, program, size))
        return 1;
    memset(program, 0, sizeof program);
    flash_power_off(&flash);
    if (!flash_power_on(&flash, FLASH_RUN))
        return 1;
    Mens *m = &flash.cpu;
    m->work = work;
    m->work_size = sizeof work;
    m->output = stdout;
    m->errors = stderr;
    for (;;) {
        size_t pc = m->address;
        unsigned reg = m->reg;
        MensSignals s;
        bool done = mens_step(m, &s);
        if (fprintf(stderr, "回路 gates=%zu store=%d work=%02X%02X%02X%02X "
                    "branch=%d zero=%d take=%d\n", mens_gates(&s), s.store,
                    (unsigned)work[0], (unsigned)work[1], (unsigned)work[2],
                    (unsigned)work[3], s.decode[7], s.zero, s.take) < 0)
            return 1;
        if (done) {
            if (fprintf(stderr, "%02X %02X: 番地%zu→%zu レジスタ%u→%u\n",
                        (unsigned)s.opcode.value, (unsigned)s.operand.value,
                        pc, m->address, reg, (unsigned)m->reg) < 0)
                return 1;
            continue;
        }
        if (!m->waiting || m->input_ready || m->halted)
            return 1;
        if (fprintf(stderr, "入力待ち 番地%zu レジスタ%u\n",
                    m->address, (unsigned)m->reg) < 0 || fflush(stderr) != 0)
            return 1;
        int byte = getchar();
        if (byte == EOF)
            return ferror(stdin) ? 1 : 0;
        m->input = (uint8_t)byte;
        m->input_ready = true;
    }
}
