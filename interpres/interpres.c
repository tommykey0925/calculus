#include "interpres.h"

#include <stdbool.h>
#include <string.h>

static bool encode(const char *line, size_t length, uint8_t *out)
{
    if (length == 7 && memcmp(line, "MONSTRA", 7) == 0) {
        out[0] = 0x03;
        out[1] = 0;
    } else if (length == 5 && memcmp(line, "SISTE", 5) == 0) {
        out[0] = 0x04;
        out[1] = 0;
    } else {
        if (length <= 5) {
            return false;
        }
        if (memcmp(line, "PONE ", 5) == 0) {
            out[0] = 0x01;
        } else if (memcmp(line, "ADDE ", 5) == 0) {
            out[0] = 0x02;
        } else {
            return false;
        }
        unsigned value = 0;
        for (size_t i = 5; i < length; ++i) {
            if (line[i] < '0' || line[i] > '9') {
                return false;
            }
            value = value * 10 + (unsigned)(line[i] - '0');
            if (value > UINT8_MAX) {
                return false;
            }
        }
        out[1] = (uint8_t)value;
    }
    return true;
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
    return used;
}
