#include "byte.h"

#include <assert.h>
#include <stdio.h>

static void test_add(void)
{
    unsigned pairs = 0, overflows = 0;
    for (unsigned a = 0; a < 256; ++a) {
        for (unsigned b = 0; b < 256; ++b) {
            MensAddition result = mens_add((uint8_t)a, (uint8_t)b);
            assert(result.sum == (uint8_t)(a + b));
            for (unsigned i = 0; i < 8; ++i) {
                const MensStage *stage = &result.bits[i];
                unsigned mask = (2u << i) - 1;
                assert(stage->carry.out == ((a & mask) + (b & mask) > mask));
                assert(stage->sum.gates[0].b == (i && result.bits[i - 1].carry.out));
                assert(stage->carry.a == stage->pair.gates[0].out);
                assert(stage->carry.b == stage->sum.gates[0].out);
            }
            ++pairs;
            overflows += result.bits[7].carry.out;
            if ((a == 2 && b == 3) || (a == 255 && b == 1)) {
                printf("%u+%u=%u carries(low first)=", a, b, (unsigned)result.sum);
                for (unsigned i = 0; i < 8; ++i)
                    printf("%d", result.bits[i].carry.out);
                putchar('\n');
            }
        }
    }
    printf("pairs=%u overflows=%u\n", pairs, overflows);
}

static void test_register(void)
{
    unsigned steps = 0;
    for (unsigned old = 0; old < 256; ++old) {
        for (unsigned data = 0; data < 256; ++data) {
            MemoriaStep hold = memoria_step((uint8_t)old, (uint8_t)data, false);
            MemoriaStep write = memoria_step(hold.value, (uint8_t)data, true);
            assert(hold.value == old && write.value == data);
            for (unsigned i = 0; i < 8; ++i) {
                const MemoriaCell *c = &write.bits[i];
                assert(hold.bits[i].set_n.out && hold.bits[i].reset_n.out);
                assert(c->set_n.out != c->reset_n.out);
                assert(c->first_not_q == !(c->reset_n.out && ((old >> i) & 1u)));
                assert(c->q.out != c->not_q.out);
                assert(c->q.b == c->not_q.out && c->not_q.b == c->q.out);
            }
            steps += 2;
        }
    }
    MemoriaStep load = memoria_step(0, 2, true);
    MemoriaStep hold = memoria_step(load.value, 255, false);
    MemoriaStep write = memoria_step(hold.value, mens_add(hold.value, 3).sum, true);
    assert(write.value == 5);
    const MemoriaCell *bit = &write.bits[0];
    printf("bit0 set_n=%d reset_n=%d not_q=%d->%d q=%d\n",
           bit->set_n.out, bit->reset_n.out, bit->first_not_q, bit->not_q.out, bit->q.out);
    printf("steps=%u register=0->%d->%d->%d\n", steps, load.value, hold.value, write.value);
}

int main(void)
{
    test_add();
    test_register();
}
