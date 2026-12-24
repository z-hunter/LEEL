#include "execute.h"

#include "primitives.h"

#include <stdint.h>
#include <stdlib.h>

#define LEEL_EXECUTE_MAX_DEPTH 64U

static bool block_error(LeelVm *vm, LeelBlockStatus status)
{
    const char *message = status == LEEL_BLOCK_OUT_OF_MEMORY ? "out of memory during Block operation"
        : status == LEEL_BLOCK_INVALIDATED ? "Block is invalid"
        : status == LEEL_BLOCK_NOT_FOUND ? "Code refers to a missing Block slot"
        : status == LEEL_BLOCK_OUT_OF_RANGE ? "Code refers to an invalid Block slot"
        : status == LEEL_BLOCK_TYPE_MISMATCH ? "slot write requires the existing value type"
        : "invalid Block operation";
    LeelErrorCategory category = status == LEEL_BLOCK_OUT_OF_MEMORY ? LEEL_ERROR_OUT_OF_MEMORY
        : status == LEEL_BLOCK_TYPE_MISMATCH ? LEEL_ERROR_TYPE : LEEL_ERROR_INVALID_ARGUMENT;
    return leel_vm_set_diagnostic(vm, category, message);
}

static bool resolve_slot(LeelVm *vm, const LeelCode *code,
                         LeelBlock **owner, LeelBlockSlotRef *slot)
{
    LeelBlockStatus status = leel_block_resolve_id(&vm->root, code->operand, owner);
    if (status != LEEL_BLOCK_OK) return block_error(vm, status);
    if (code->slot_kind != LEEL_BLOCK_SLOT_NAMED
            && code->slot_kind != LEEL_BLOCK_SLOT_NUMERIC) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                      "Code has an invalid slot kind");
    }
    *slot = (LeelBlockSlotRef){ (LeelBlockSlotKind)code->slot_kind,
                                code->slot_index, code->operand };
    return true;
}

static bool execute_block_depth(LeelVm *vm, LeelBlock *block, FILE *output,
                                unsigned depth);
static bool execute_stack_block_depth(LeelVm *vm, FILE *output, unsigned depth);

static bool execute_slot_read(LeelVm *vm, const LeelCode *code, bool reference)
{
    LeelBlock *owner;
    LeelBlockSlotRef slot;
    LeelValue value = LEEL_VALUE_INIT;
    LeelBlockStatus status;

    if (!resolve_slot(vm, code, &owner, &slot)) return false;
    status = leel_block_read(owner, slot, &value);
    if (status != LEEL_BLOCK_OK) return block_error(vm, status);
    if (reference && value.type != LEEL_VALUE_BLOCK && value.type != LEEL_VALUE_CODE) {
        leel_value_clear(&value);
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_TYPE,
                                      "reference Code no longer targets a Block or Code");
    }
    if (!leel_vm_push(vm, &value)) {
        leel_value_clear(&value);
        return false;
    }
    leel_value_clear(&value);
    return true;
}

static bool execute_slot_write(LeelVm *vm, const LeelCode *code)
{
    LeelBlock *owner;
    LeelBlockSlotRef slot;
    LeelBlockStatus status;

    if (!resolve_slot(vm, code, &owner, &slot)) return false;
    if (vm->size <= vm->frame_base) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_STACK_UNDERFLOW, "stack underflow");
    }
    status = leel_block_write(owner, slot, &vm->values[vm->size - 1]);
    if (status != LEEL_BLOCK_OK) return block_error(vm, status);
    return leel_vm_drop(vm);
}

static bool execute_primitive(LeelVm *vm, const LeelCode *code, FILE *output)
{
    const LeelPrimitive *table;
    size_t count;

    table = leel_primitive_table(&count);
    if (code->operand >= (uint64_t)count) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                      "Code has an invalid primitive index");
    }
    return leel_primitive_execute(vm, table[(size_t)code->operand].name, output);
}

static bool execute_instruction(LeelVm *vm, const LeelValue *instruction,
                                const LeelContract *contract, const LeelValue *inputs,
                                size_t input_count,
                                FILE *output, unsigned depth)
{
    const LeelCode *code = &instruction->as.code;
    LeelBlock *owner;
    LeelBlockSlotRef slot;
    LeelValue target = LEEL_VALUE_INIT;
    LeelBlockStatus status;

    switch (code->opcode) {
    case LEEL_CODE_PRIMITIVE:
        return execute_primitive(vm, code, output);
    case LEEL_CODE_READ_SLOT:
        return execute_slot_read(vm, code, false);
    case LEEL_CODE_REF_SLOT:
        return execute_slot_read(vm, code, true);
    case LEEL_CODE_WRITE_SLOT:
        return execute_slot_write(vm, code);
    case LEEL_CODE_REF_PRIMITIVE:
    {
        size_t count;
        (void)leel_primitive_table(&count);
        if (code->operand >= (uint64_t)count) {
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                          "Code has an invalid primitive reference");
        }
        {
            LeelValue reference = leel_value_primitive_code((size_t)code->operand);
            return leel_vm_push(vm, &reference);
        }
    }
    case LEEL_CODE_READ_LOCAL:
        if (contract == NULL || code->operand >= (uint64_t)input_count
                || contract->inputs[(size_t)code->operand].name == NULL) {
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                          "Code refers to an unavailable named input");
        }
        return leel_vm_push(vm, &inputs[(size_t)code->operand]);
    case LEEL_CODE_CALL_SLOT:
        if (!resolve_slot(vm, code, &owner, &slot)) return false;
        status = leel_block_read(owner, slot, &target);
        if (status != LEEL_BLOCK_OK) return block_error(vm, status);
        if (target.type != LEEL_VALUE_BLOCK || !leel_block_is_alive(target.as.block)) {
            leel_value_clear(&target);
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_TYPE,
                                          "call target is not a live Block");
        }
        if (!execute_block_depth(vm, target.as.block, output, depth + 1)) {
            leel_value_clear(&target);
            return false;
        }
        leel_value_clear(&target);
        return true;
    case LEEL_CODE_EXECUTE:
        return execute_stack_block_depth(vm, output, depth + 1);
    default:
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                      "Block contains an invalid Code opcode");
    }
}

static void clear_values(LeelValue *values, size_t count)
{
    size_t index;
    for (index = 0; index < count; index++) leel_value_clear(&values[index]);
}

static bool execute_block_depth(LeelVm *vm, LeelBlock *block, FILE *output,
                                unsigned depth)
{
    const LeelContract *contract;
    LeelAbstractEffect inferred = {0};
    LeelValue *snapshot = NULL;
    size_t input_count;
    size_t output_count;
    size_t base;
    size_t previous_base;
    size_t index;
    size_t snapshot_count = 0;
    bool entered = false;
    bool ok = false;
    LeelDiagnostic saved = {0};

    if (depth > LEEL_EXECUTE_MAX_DEPTH) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                      "Block call depth limit exceeded");
    }
    if (block == NULL || !leel_block_is_alive(block)) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT, "cannot call an invalid Block");
    }
    contract = leel_block_contract(block);
    if (contract == NULL) {
        if (!leel_contract_infer_block_effect(vm, block, &inferred)) return false;
    }
    if (contract != NULL && ((contract->input_count != 0 && contract->inputs == NULL)
            || (contract->output_count != 0 && contract->outputs == NULL))) {
        leel_contract_abstract_effect_clear(&inferred);
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                      "Block has an invalid contract shape");
    }
    input_count = contract != NULL ? contract->input_count : 0;
    output_count = contract != NULL ? contract->output_count : inferred.count;
    if (vm->size < vm->frame_base || input_count > vm->size - vm->frame_base) {
        leel_contract_abstract_effect_clear(&inferred);
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_STACK_UNDERFLOW,
                                      "not enough values for Block inputs");
    }
    base = vm->size - input_count;
    if (output_count > SIZE_MAX - base) {
        leel_contract_abstract_effect_clear(&inferred);
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                      "Block contract stack effect is too large");
    }
    for (index = 0; index < input_count; index++) {
        const LeelValue *input = &vm->values[base + index];
        if (input->type != contract->inputs[index].type) {
            leel_contract_abstract_effect_clear(&inferred);
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_TYPE, "Block input type mismatch");
        }
        if (input->type == LEEL_VALUE_BLOCK && !leel_block_is_alive(input->as.block)) {
            leel_contract_abstract_effect_clear(&inferred);
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                          "Block input is invalid");
        }
    }
    if (input_count > SIZE_MAX / sizeof(*snapshot)) {
        leel_contract_abstract_effect_clear(&inferred);
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_OUT_OF_MEMORY,
                                      "Block input snapshot is too large");
    }
    if (input_count != 0) {
        /* Retain only this call's input suffix; it also backs named-local reads. */
        snapshot = (LeelValue *)calloc(input_count, sizeof(*snapshot));
        if (snapshot == NULL) {
            free(snapshot);
            leel_contract_abstract_effect_clear(&inferred);
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_OUT_OF_MEMORY,
                                          "unable to allocate Block call frame");
        }
        for (index = 0; index < input_count; index++) {
            if (!leel_value_copy(&vm->values[base + index], &snapshot[index])) {
                clear_values(snapshot, snapshot_count);
                free(snapshot);
                leel_contract_abstract_effect_clear(&inferred);
                return leel_vm_set_diagnostic(vm, LEEL_ERROR_OUT_OF_MEMORY,
                                              "unable to retain Block input snapshot");
            }
            snapshot_count++;
        }
    }
    if (!leel_vm_enter_frame(vm, input_count, &previous_base)) goto done;
    entered = true;
    {
        size_t write = base;
        for (index = 0; index < input_count; index++) {
            size_t source = base + index;
            if (contract != NULL && contract->inputs[index].name == NULL) {
                if (source != write) {
                    vm->values[write] = vm->values[source];
                    vm->values[source] = (LeelValue)LEEL_VALUE_INIT;
                }
                write++;
            } else {
                leel_value_clear(&vm->values[source]);
            }
        }
        vm->size = write;
    }
    for (index = 0; index < block->numeric_count; index++) {
        const LeelValue *item = &block->numeric[index];
        if (item->type == LEEL_VALUE_CODE) {
            if (!execute_instruction(vm, item, contract, snapshot, input_count,
                                     output, depth)) {
                goto rollback;
            }
        } else if (item->type != LEEL_VALUE_NONE) {
            if (!leel_vm_push(vm, item)) goto rollback;
        } else {
            leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                   "Block contains an empty numeric slot");
            goto rollback;
        }
    }
    if (vm->size != base + output_count) {
        leel_vm_set_diagnostic(vm, LEEL_ERROR_TYPE,
                               "Block output count does not match its contract");
        goto rollback;
    }
    for (index = 0; index < output_count; index++) {
        LeelValueType expected = contract != NULL
            ? contract->outputs[index] : inferred.values[index].type;
        if (vm->values[base + index].type != expected) {
            leel_vm_set_diagnostic(vm, LEEL_ERROR_TYPE,
                                   "Block output type does not match its contract");
            goto rollback;
        }
    }
    ok = true;
    goto done;

rollback:
    saved = vm->diagnostic;
    while (vm->size > base) leel_value_clear(&vm->values[--vm->size]);
    /* The original stack already had this capacity, so rollback transfers without allocation. */
    for (index = 0; index < input_count; index++) {
        vm->values[base + index] = snapshot[index];
        snapshot[index] = (LeelValue)LEEL_VALUE_INIT;
    }
    vm->size = base + input_count;

done:
    if (entered && !leel_vm_leave_frame(vm, previous_base)) ok = false;
    if (!ok && saved.category != LEEL_ERROR_NONE) {
        leel_vm_set_position(vm, saved.line, saved.column);
        leel_vm_set_diagnostic(vm, saved.category, saved.message);
    }
    clear_values(snapshot, snapshot_count);
    free(snapshot);
    leel_contract_abstract_effect_clear(&inferred);
    return ok;
}

bool leel_execute_block(LeelVm *vm, LeelBlock *block, FILE *output)
{
    if (vm == NULL || output == NULL) return false;
    return execute_block_depth(vm, block, output, 0);
}

static bool execute_stack_block_depth(LeelVm *vm, FILE *output, unsigned depth)
{
    LeelValue operand;
    size_t index;
    bool ok;

    if (vm->size <= vm->frame_base) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_STACK_UNDERFLOW,
                                      "stack underflow at execute");
    }
    index = --vm->size;
    operand = vm->values[index];
    vm->values[index] = (LeelValue)LEEL_VALUE_INIT;
    if (operand.type != LEEL_VALUE_BLOCK || !leel_block_is_alive(operand.as.block)) {
        leel_vm_set_diagnostic(vm, LEEL_ERROR_TYPE, "execute requires a live Block");
        ok = false;
    } else {
        ok = execute_block_depth(vm, operand.as.block, output, depth);
    }
    if (ok) {
        leel_value_clear(&operand);
    } else {
        /* Pop freed this exact slot, so failure restoration transfers without allocation. */
        vm->values[vm->size++] = operand;
        operand = (LeelValue)LEEL_VALUE_INIT;
    }
    return ok;
}

bool leel_execute_stack_block(LeelVm *vm, FILE *output)
{
    if (vm == NULL || output == NULL) return false;
    return execute_stack_block_depth(vm, output, 0);
}
