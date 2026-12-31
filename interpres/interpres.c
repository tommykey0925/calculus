#include "interpres.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static bool decimal(const char *digits, size_t length, uint8_t *result)
{
    unsigned value = 0;
    for (size_t i = 0; i < length; ++i) {
        if (digits[i] < '0' || digits[i] > '9') {
            return false;
        }
        value = value * 10 + (unsigned)(digits[i] - '0');
        if (value > UINT8_MAX) {
            return false;
        }
    }
    if (length == 0) {
        return false;
    }
    *result = (uint8_t)value;
    return true;
}

static bool encode(const char *line, size_t length, uint8_t *out)
{
    static const struct {
        const char *name;
        uint8_t opcode;
        bool operand;
    } instructions[] = {
        {"PONE", 1, true}, {"ADDE", 2, true}, {"MONSTRA", 3, false},
        {"SISTE", 4, false}, {"LEGE", 5, false}, {"EMITTE", 6, false},
        {"SALTAZ", 7, true}, {"SALTA", 8, true}, {"SCRIBE", 9, true},
    };
    const char *space = memchr(line, ' ', length);
    size_t n = space ? (size_t)(space - line) : length;
    for (size_t i = 0; i < sizeof instructions / sizeof instructions[0]; ++i) {
        if (strlen(instructions[i].name) == n && !memcmp(line, instructions[i].name, n)) {
            out[0] = instructions[i].opcode;
            out[1] = 0;
            if (!instructions[i].operand) {
                return !space;
            }
            return space && decimal(space + 1, length - n - 1, out + 1);
        }
    }
    return false;
}

size_t interpres_assemble(const char *source, size_t length,
                          uint8_t *program, size_t capacity)
{
    size_t used = 0;
    while (length > 0) {
        const char *end = memchr(source, '\n', length);
        size_t n = end ? (size_t)(end - source) : length;
        size_t line_length = n;
        if (end && n > 0 && source[n - 1] == '\r') {
            --line_length;
        }
        if (capacity - used < 2 || !encode(source, line_length, program + used)) {
            return 0;
        }
        used += 2;
        size_t consumed = n + (end != NULL);
        source += consumed;
        length -= consumed;
    }
    /* 前方への分岐は命令列の末尾が決まってから検査する。 */
    for (size_t i = 0; i < used; i += 2) {
        if ((program[i] == 7 || program[i] == 8) &&
            (program[i + 1] % 2 != 0 || program[i + 1] >= used)) {
            return 0;
        }
    }
    return used;
}
size_t interpres_compile(const char *source, size_t length,
                         uint8_t *program, size_t capacity)
{
    if (length == 0) {
        return 0;
    }
    const char *plus = memchr(source, '+', length);
    if (!plus) {
        return 0;
    }
    size_t split = (size_t)(plus - source);
    uint8_t left, right;
    if (!decimal(source, split, &left) || !decimal(plus + 1, length - split - 1, &right)) {
        return 0;
    }
    char assembly[sizeof "PONE 255\nADDE 255\nMONSTRA\nSISTE"];
    int n = snprintf(assembly, sizeof assembly, "PONE %u\nADDE %u\nMONSTRA\nSISTE",
                     (unsigned)left, (unsigned)right);
    if (n < 0 || (size_t)n >= sizeof assembly) {
        return 0;
    }
    return interpres_assemble(assembly, (size_t)n, program, capacity);
}
