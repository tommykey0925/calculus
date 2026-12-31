#ifndef NEXUS_H
#define NEXUS_H

#include <stdbool.h>

typedef struct {
    bool a, b, out;
} NexusGate;

static inline NexusGate nexus_nand(bool a, bool b)
{
    return (NexusGate){a, b, !(a && b)};
}

typedef struct {
    NexusGate gates[4];
} NexusXor;

static inline NexusXor nexus_xor(bool a, bool b)
{
    NexusXor circuit;
    NexusGate *g = circuit.gates;
    g[0] = nexus_nand(a, b);
    g[1] = nexus_nand(a, g[0].out);
    g[2] = nexus_nand(b, g[0].out);
    g[3] = nexus_nand(g[1].out, g[2].out);
    return circuit;
}

#endif
