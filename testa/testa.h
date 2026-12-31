#ifndef TESTA_H
#define TESTA_H

/* NUCLEUS_BOOT に続けて番地10に置く。V (86) に170を足すと0になる。 */
#define TESTA_LOOP \
    "LEGE\n"       \
    "ADDE 170\n"   \
    "SALTAZ 20\n"  \
    "PONE 63\n"    \
    "SALTA 22\n"   \
    "PONE 49\n"    \
    "EMITTE\n"     \
    "SALTA 10\n"

#endif
