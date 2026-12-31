#include "testa.h"
#include "../imago/imago.h"
#include "../interpres/interpres.h"
#include "../nucleus/nucleus.h"

#include <assert.h>

static bool respond(struct imago *m, uint8_t input, int expected)
{
    m->output = tmpfile();
    assert(m->output);
    m->input = input;
    m->input_ready = true;
    struct imago_trace t;
    while (imago_step(m, &t)) {
        if (t.ins.opcode == 7) {
            printf("SALTAZ %zu→%zu レジスタ=%u\n", t.address, t.next_address, (unsigned)t.reg);
        }
    }
    rewind(m->output);
    int reply = fgetc(m->output);
    printf("入力=%u 応答=%d 番地=%zu 待機=%d\n", (unsigned)input, reply, m->address, m->waiting);
    bool ok = reply == expected && fgetc(m->output) == EOF && !ferror(m->output)
              && m->waiting && !m->halted && !m->input_ready && m->address == 10;
    fclose(m->output);
    m->output = NULL;
    return ok;
}

int main(void)
{
    const char source[] = NUCLEUS_BOOT TESTA_LOOP;
    uint8_t program[64];
    size_t n = interpres_assemble(source, sizeof source - 1, program, sizeof program);
    assert(n);
    struct imago m = imago_load(program, n);
    uint8_t work[4];
    m.work = work;
    m.work_size = sizeof work;
    m.output = NULL;
    while (imago_step(&m, NULL)) {
    }
    assert(m.waiting && m.address == 10);
    struct imago other = m;
    bool known = respond(&m, 'V', '1');
    bool unknown = respond(&other, 'X', '?');
    if (!known || !unknown) {
        return 1;
    }
    assert(respond(&other, 0, '?'));
    assert(respond(&other, 255, '?'));
    assert(respond(&other, 'V', '1'));
    return 0;
}
