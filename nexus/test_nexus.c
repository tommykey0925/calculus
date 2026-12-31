#include "nexus.h"

#include <assert.h>
#include <stdio.h>

int main(void)
{
    // 入力順は 00, 01, 10, 11。各列は配線順のゲート出力。
    static const bool expected[4][4] = {
        {1, 1, 1, 0},
        {1, 1, 0, 1},
        {1, 0, 1, 1},
        {0, 1, 1, 0},
    };
    for (unsigned i = 0; i < 4; ++i) {
        bool a = i >= 2, b = i % 2 != 0;
        NexusGate single = nexus_nand(a, b);
        assert(single.a == a && single.b == b && single.out == expected[i][0]);

        NexusXor circuit = nexus_xor(a, b);
        const NexusGate *g = circuit.gates;
        size_t count = sizeof circuit.gates / sizeof *g;
        assert(count == 4);
        assert(g[0].a == a && g[0].b == b);
        assert(g[1].a == a && g[1].b == g[0].out);
        assert(g[2].a == b && g[2].b == g[0].out);
        assert(g[3].a == g[1].out && g[3].b == g[2].out);
        printf("%d%d NAND=%d XOR=%d gates=%zu", a, b, single.out, g[3].out, count);
        for (size_t j = 0; j < count; ++j) {
            assert(g[j].out == expected[i][j]);
            printf(" g%zu(%d,%d)=%d", j, g[j].a, g[j].b, g[j].out);
        }
        putchar('\n');
    }
}
