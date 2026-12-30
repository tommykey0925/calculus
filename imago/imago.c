#include "imago.h"

struct imago imago_load(const uint8_t *memory, size_t size)
{
    return (struct imago){.memory = memory, .size = size};
}

void imago_reset(struct imago *machine)
{
    *machine = imago_load(machine->memory, machine->size);
}

bool imago_fetch(const struct imago *machine, struct instruction *out)
{
    size_t address = machine->address;
    if (!machine->memory || address >= machine->size || machine->size - address < 2) {
        return false;
    }
    out->opcode = machine->memory[address];
    out->value = machine->memory[address + 1];
    return true;
}
