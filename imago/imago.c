#include "imago.h"

struct imago imago_load(const uint8_t *memory, size_t size)
{
    return (struct imago){
        .memory = memory, .size = size, .output = stdout, .errors = stderr,
    };
}

void imago_reset(struct imago *machine)
{
    machine->address = 0;
    machine->reg = 0;
    machine->halted = false;
    machine->waiting = false;
    machine->input_ready = false;
    machine->input = 0;
}

bool imago_fetch(const struct imago *machine, struct instruction *out)
{
    size_t address = machine->address;
    if (machine->halted || !machine->memory || address % 2 != 0 ||
        address >= machine->size ||
        machine->size - address < 2) {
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

    uint8_t result = machine->reg;
    size_t next = machine->address + 2;
    bool displayed = false;
    switch (ins.opcode) {
    case 0x01:
        result = ins.value;
        break;
    case 0x02:
        result = (uint8_t)(machine->reg + ins.value);
        break;
    case 0x03:
        if (ins.value != 0 || !machine->output ||
            fprintf(machine->output, "%u", (unsigned)result) < 0 ||
            fflush(machine->output) != 0) {
            return false;
        }
        displayed = true;
        break;
    case 0x04:
        if (ins.value != 0) {
            return false;
        }
        machine->halted = true;
        break;
    case 0x05:
        if (ins.value != 0) {
            return false;
        }
        if (!machine->input_ready) {
            machine->waiting = true;
            return false;
        }
        result = machine->input;
        machine->input_ready = false;
        machine->waiting = false;
        break;
    case 0x06:
        if (ins.value != 0 || !machine->output ||
            fputc(result, machine->output) == EOF || fflush(machine->output) != 0) {
            return false;
        }
        break;
    case 0x07:
    case 0x08:
        if (ins.value % 2 != 0 || (size_t)ins.value + 2 > machine->size) {
            return false;
        }
        if (ins.opcode == 0x08 || result == 0) {
            next = ins.value;
        }
        break;
    case 0x09:
        if (!machine->work || ins.value >= machine->work_size) {
            return false;
        }
        machine->work[ins.value] = result;
        break;
    default:
        machine->halted = true;
        if (machine->errors) {
            fprintf(machine->errors, "番地%zu: 未知の命令 %02X\n",
                    machine->address, (unsigned)ins.opcode);
            fflush(machine->errors);
        }
        return false;
    }

    if (trace) {
        *trace = (struct imago_trace){
            .address = machine->address, .next_address = next, .ins = ins,
            .reg = machine->reg, .next_reg = result,
            .displayed = displayed, .halted = machine->halted,
        };
    }
    machine->reg = result;
    machine->address = next;
    return true;
}
