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

bool imago_step(struct imago *machine, struct imago_trace *trace)
{
    struct instruction ins;
    if (!imago_fetch(machine, &ins)) {
        return false;
    }

    uint8_t result;
    switch (ins.opcode) {
    case 0x01:
        result = ins.value;
        break;
    case 0x02:
        result = (uint8_t)(machine->reg + ins.value);
        break;
    default:
        return false;
    }

    size_t next = machine->address + 2;
    if (trace) {
        *trace = (struct imago_trace){
            .address = machine->address, .next_address = next, .ins = ins,
            .reg = machine->reg, .next_reg = result,
        };
    }
    machine->reg = result;
    machine->address = next;
    return true;
}
