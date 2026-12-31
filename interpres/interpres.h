#ifndef INTERPRES_H
#define INTERPRES_H

#include <stddef.h>
#include <stdint.h>

/* 成功時はバイト数、失敗時は0。失敗時の出力は使わない。入力と出力は重ねない。 */
size_t interpres_assemble(const char *source, size_t length,
                          uint8_t *program, size_t capacity);

size_t interpres_compile(const char *source, size_t length,
                         uint8_t *program, size_t capacity);

#endif
