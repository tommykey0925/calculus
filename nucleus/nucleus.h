#ifndef NUCLEUS_H
#define NUCLEUS_H

/* Testa の先頭命令を直後に連結してから変換する。 */
#define NUCLEUS_BOOT \
    "SCRIBE 0\n"     \
    "SCRIBE 1\n"     \
    "SCRIBE 2\n"     \
    "SCRIBE 3\n"     \
    "SALTA 10\n"

#endif
