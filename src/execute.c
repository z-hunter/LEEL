#include "execute.h"

#include "primitives.h"

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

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
                                unsigned depth, LeelBlock *self);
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

static void restore_stack_suffix(LeelVm *vm, size_t base,
                                 LeelValue *snapshot, size_t count)
{
    size_t index;
    while (vm->size > base) leel_value_clear(&vm->values[--vm->size]);
    /* The original stack already had this capacity; transfer retained values back. */
    for (index = 0; index < count; index++) {
        vm->values[base + index] = snapshot[index];
        snapshot[index] = (LeelValue)LEEL_VALUE_INIT;
    }
    vm->size = base + count;
}

static bool execute_slot_call(LeelVm *vm, const LeelCode *code,
                              FILE *output, unsigned depth)
{
    LeelBlock *owner;
    LeelBlockSlotRef slot;
    LeelValue target = LEEL_VALUE_INIT;
    LeelBlockStatus status;
    LeelBlock *self;
    size_t implicit_receiver_index = SIZE_MAX;

    if (!resolve_slot(vm, code, &owner, &slot)) return false;
    status = leel_block_read(owner, slot, &target);
    if (status != LEEL_BLOCK_OK) return block_error(vm, status);
    if (target.type != LEEL_VALUE_BLOCK || !leel_block_is_alive(target.as.block)) {
        leel_value_clear(&target);
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_TYPE,
                                      "call target is not a live Block");
    }
    self = code->opcode == LEEL_CODE_CALL_METHOD ? owner : target.as.block;
    if (code->opcode == LEEL_CODE_CALL_STANDARD_METHOD) {
        const LeelContract *method_contract = leel_block_contract(target.as.block);
        size_t receiver_index;
        if (method_contract == NULL || method_contract->input_count == 0
                || vm->size < vm->frame_base
                || method_contract->input_count > vm->size - vm->frame_base) {
            leel_value_clear(&target);
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                          "standard method requires a Block receiver first");
        }
        receiver_index = vm->size - method_contract->input_count;
        if (vm->values[receiver_index].type != LEEL_VALUE_BLOCK
                || !leel_block_is_alive(vm->values[receiver_index].as.block)) {
            leel_value_clear(&target);
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_TYPE,
                                          "standard method receiver must be a live Block");
        }
        self = vm->values[receiver_index].as.block;
    } else if (code->opcode == LEEL_CODE_CALL_IMPLICIT_METHOD) {
        const LeelContract *method_contract = leel_block_contract(target.as.block);
        size_t method_input_count = method_contract != NULL ? method_contract->input_count : 0;
        size_t receiver_index;
        if (method_input_count == 0 || vm->size < vm->frame_base
                || method_input_count > vm->size - vm->frame_base) {
            if (vm->size > vm->frame_base) leel_value_clear(&vm->values[--vm->size]);
            leel_value_clear(&target);
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                          "implicit method needs a receiver contract");
        }
        receiver_index = vm->size - 1;
        if (vm->values[receiver_index].type != LEEL_VALUE_BLOCK
                || !leel_block_is_alive(vm->values[receiver_index].as.block)) {
            leel_value_clear(&vm->values[--vm->size]);
            leel_value_clear(&target);
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_TYPE,
                                          "implicit method receiver must be a live Block");
        }
        self = vm->values[receiver_index].as.block;
        /* Emitted after explicit arguments; move receiver to contract input zero. */
        receiver_index = vm->size - method_input_count;
        implicit_receiver_index = receiver_index;
        {
            LeelValue receiver = vm->values[vm->size - 1];
            memmove(&vm->values[receiver_index + 1], &vm->values[receiver_index],
                    (vm->size - receiver_index - 1) * sizeof(*vm->values));
            vm->values[receiver_index] = receiver;
        }
    }
    if (!execute_block_depth(vm, target.as.block, output, depth + 1, self)) {
        if (implicit_receiver_index != SIZE_MAX && vm->size > implicit_receiver_index) {
            LeelValue receiver = vm->values[implicit_receiver_index];
            memmove(&vm->values[implicit_receiver_index],
                    &vm->values[implicit_receiver_index + 1],
                    (vm->size - implicit_receiver_index - 1) * sizeof(*vm->values));
            vm->values[vm->size - 1] = receiver;
            leel_value_clear(&vm->values[--vm->size]);
        }
        leel_value_clear(&target);
        return false;
    }
    leel_value_clear(&target);
    return true;
}

static bool execute_instruction(LeelVm *vm, const LeelValue *instruction,
                                const LeelContract *contract, const LeelValue *inputs,
                                size_t input_count,
                                FILE *output, unsigned depth)
{
    const LeelCode *code = &instruction->as.code;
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
    case LEEL_CODE_READ_LOCAL_FIELD:
    {
        LeelBlock *source;
        if (contract == NULL || code->operand >= (uint64_t)input_count
                || code->operand >= (uint64_t)contract->input_count
                || contract->inputs[(size_t)code->operand].type != LEEL_VALUE_BLOCK) {
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                          "Code refers to an unavailable Block input");
        }
        if (inputs[(size_t)code->operand].type != LEEL_VALUE_BLOCK
                || !leel_block_is_alive(inputs[(size_t)code->operand].as.block)) {
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_TYPE,
                                          "dynamic field input is not a live Block");
        }
        source = inputs[(size_t)code->operand].as.block;
        if (code->slot_kind == LEEL_BLOCK_SLOT_NAMED) {
            LeelValue key = LEEL_VALUE_INIT;
            if (code->key == NULL) {
                return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                              "Code has no dynamic field name");
            }
            key.type = LEEL_VALUE_STRING;
            key.as.string = code->key;
            status = leel_block_find_name(source,
                (const char *)leel_value_string_bytes(&key), &slot);
        } else if (code->slot_kind == LEEL_BLOCK_SLOT_NUMERIC) {
            status = leel_block_find_numeric(source, code->slot_index, &slot);
        } else {
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                          "Code has an invalid dynamic field kind");
        }
        if (status == LEEL_BLOCK_NOT_FOUND && code->slot_kind == LEEL_BLOCK_SLOT_NAMED) {
            LeelValue key = LEEL_VALUE_INIT;
            key.type = LEEL_VALUE_STRING;
            key.as.string = code->key;
            leel_vm_set_context(vm, leel_value_string_bytes(&key),
                                leel_value_string_length(&key));
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                          "dynamic Block field not found");
        }
        if (status == LEEL_BLOCK_OUT_OF_RANGE) {
            char context[32];
            int length = snprintf(context, sizeof(context), "%llu",
                                  (unsigned long long)code->slot_index);
            if (length > 0) leel_vm_set_context(vm, context, (size_t)length);
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                          "dynamic Block index out of range");
        }
        if (status != LEEL_BLOCK_OK) return block_error(vm, status);
        status = leel_block_read(source, slot, &target);
        if (status != LEEL_BLOCK_OK) return block_error(vm, status);
        if (target.type == LEEL_VALUE_BLOCK && !leel_block_is_alive(target.as.block)) {
            leel_value_clear(&target);
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                          "dynamic Block field contains an invalid Block");
        }
        if (!leel_vm_push(vm, &target)) {
            leel_value_clear(&target);
            return false;
        }
        leel_value_clear(&target);
        return true;
    }
    case LEEL_CODE_CALL_SLOT:
    case LEEL_CODE_CALL_METHOD:
    case LEEL_CODE_CALL_STANDARD_METHOD:
    case LEEL_CODE_CALL_IMPLICIT_METHOD:
        return execute_slot_call(vm, code, output, depth);
    case LEEL_CODE_EXECUTE:
        return execute_stack_block_depth(vm, output, depth + 1);
    case LEEL_CODE_READ_SELF:
        if (vm->current_self == NULL || !leel_block_is_alive(vm->current_self)) {
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                          "self is unavailable in this call");
        }
        {
            LeelValue self = LEEL_VALUE_INIT;
            self.type = LEEL_VALUE_BLOCK;
            self.as.block = vm->current_self;
            return leel_vm_push(vm, &self);
        }
    case LEEL_CODE_READ_SELF_SLOT:
    case LEEL_CODE_WRITE_SELF_SLOT:
        if (vm->current_self == NULL || !leel_block_is_alive(vm->current_self)) {
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                          "self is unavailable in this call");
        }
        slot = (LeelBlockSlotRef){ (LeelBlockSlotKind)code->slot_kind,
                                   code->slot_index, vm->current_self->id };
        if (code->opcode == LEEL_CODE_READ_SELF_SLOT) {
            status = leel_block_read(vm->current_self, slot, &target);
            if (status != LEEL_BLOCK_OK) return block_error(vm, status);
            if (!leel_vm_push(vm, &target)) {
                leel_value_clear(&target);
                return false;
            }
            leel_value_clear(&target);
            return true;
        }
        if (vm->size <= vm->frame_base) {
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_STACK_UNDERFLOW,
                                          "stack underflow at self field write");
        }
        status = leel_block_write(vm->current_self, slot, &vm->values[vm->size - 1]);
        if (status != LEEL_BLOCK_OK) return block_error(vm, status);
        leel_value_clear(&vm->values[--vm->size]);
        return true;
    default:
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                      "Block contains an invalid Code opcode");
    }
}

static bool execute_body(LeelVm *vm, LeelBlock *block, const LeelContract *contract,
                         const LeelValue *inputs, size_t input_count,
                         FILE *output, unsigned depth)
{
    size_t index;
    for (index = 0; index < block->numeric_count; index++) {
        const LeelValue *item = &block->numeric[index];
        if (item->type == LEEL_VALUE_CODE) {
            if (!execute_instruction(vm, item, contract, inputs, input_count, output, depth)) {
                return false;
            }
        } else if (item->type != LEEL_VALUE_NONE) {
            if (!leel_vm_push(vm, item)) return false;
        } else {
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                          "Block contains an empty numeric slot");
        }
    }
    return true;
}

static void clear_values(LeelValue *values, size_t count)
{
    size_t index;
    for (index = 0; index < count; index++) leel_value_clear(&values[index]);
}

static bool execute_block_depth(LeelVm *vm, LeelBlock *block, FILE *output,
                                unsigned depth, LeelBlock *self)
{
    const LeelContract *contract;
    LeelValue *snapshot = NULL;
    size_t input_count;
    size_t output_count;
    size_t base;
    size_t previous_base;
    size_t index;
    size_t snapshot_count = 0;
    bool entered = false;
    bool ok = false;
    LeelBlock *previous_self = vm->current_self;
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
        /* Uncontracted words use the caller's live stack, as in Forth. */
        vm->current_self = self;
        ok = execute_body(vm, block, NULL, NULL, 0, output, depth);
        vm->current_self = previous_self;
        return ok;
    }
    if (contract != NULL && ((contract->input_count != 0 && contract->inputs == NULL)
            || (contract->output_count != 0 && contract->outputs == NULL))) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                      "Block has an invalid contract shape");
    }
    input_count = contract != NULL ? contract->input_count : 0;
    output_count = contract->output_count;
    if (vm->size < vm->frame_base || input_count > vm->size - vm->frame_base) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_STACK_UNDERFLOW,
                                      "not enough values for Block inputs");
    }
    base = vm->size - input_count;
    if (output_count > SIZE_MAX - base) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                      "Block contract stack effect is too large");
    }
    for (index = 0; index < input_count; index++) {
        const LeelValue *input = &vm->values[base + index];
        if (input->type != contract->inputs[index].type) {
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_TYPE, "Block input type mismatch");
        }
        if (input->type == LEEL_VALUE_BLOCK && !leel_block_is_alive(input->as.block)) {
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                          "Block input is invalid");
        }
    }
    if (input_count > SIZE_MAX / sizeof(*snapshot)) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_OUT_OF_MEMORY,
                                      "Block input snapshot is too large");
    }
    if (input_count != 0) {
        /* Retain only this call's input suffix; it also backs named-local reads. */
        snapshot = (LeelValue *)calloc(input_count, sizeof(*snapshot));
        if (snapshot == NULL) {
            free(snapshot);
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_OUT_OF_MEMORY,
                                          "unable to allocate Block call frame");
        }
        for (index = 0; index < input_count; index++) {
            if (!leel_value_copy(&vm->values[base + index], &snapshot[index])) {
                clear_values(snapshot, snapshot_count);
                free(snapshot);
                return leel_vm_set_diagnostic(vm, LEEL_ERROR_OUT_OF_MEMORY,
                                              "unable to retain Block input snapshot");
            }
            snapshot_count++;
        }
    }
    if (!leel_vm_enter_frame(vm, input_count, &previous_base)) goto done;
    entered = true;
    vm->current_self = self;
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
    if (!execute_body(vm, block, contract, snapshot, input_count, output, depth)) goto rollback;
    if (vm->size != base + output_count) {
        leel_vm_set_diagnostic(vm, LEEL_ERROR_TYPE,
                               "Block output count does not match its contract");
        goto rollback;
    }
    for (index = 0; index < output_count; index++) {
        LeelValueType expected = contract->outputs[index];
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
    restore_stack_suffix(vm, base, snapshot, input_count);

done:
    if (entered && !leel_vm_leave_frame(vm, previous_base)) ok = false;
    vm->current_self = previous_self;
    if (!ok && saved.category != LEEL_ERROR_NONE) {
        leel_vm_set_position(vm, saved.line, saved.column);
        leel_vm_set_diagnostic(vm, saved.category, saved.message);
    }
    clear_values(snapshot, snapshot_count);
    free(snapshot);
    return ok;
}

bool leel_execute_block(LeelVm *vm, LeelBlock *block, FILE *output)
{
    if (vm == NULL || output == NULL) return false;
    return execute_block_depth(vm, block, output, 0, block);
}

bool leel_execute_method(LeelVm *vm, LeelBlock *block, LeelBlock *receiver, FILE *output)
{
    if (vm == NULL || output == NULL || receiver == NULL) return false;
    return execute_block_depth(vm, block, output, 0, receiver);
}

bool leel_execute_standard_method(LeelVm *vm, LeelBlock *block, FILE *output)
{
    const LeelContract *contract;
    size_t index;
    if (vm == NULL || block == NULL || output == NULL || !leel_block_is_alive(block)) return false;
    contract = leel_block_contract(block);
    if (contract == NULL || contract->input_count == 0 || vm->size < vm->frame_base
            || contract->input_count > vm->size - vm->frame_base) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                      "standard method requires a Block receiver first");
    }
    index = vm->size - contract->input_count;
    if (vm->values[index].type != LEEL_VALUE_BLOCK
            || !leel_block_is_alive(vm->values[index].as.block)) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_TYPE,
                                      "standard method receiver must be a live Block");
    }
    return execute_block_depth(vm, block, output, 0, vm->values[index].as.block);
}

bool leel_execute_implicit_method(LeelVm *vm, LeelBlock *block, LeelBlock *receiver, FILE *output)
{
    const LeelContract *contract;
    size_t index;
    LeelValue value = LEEL_VALUE_INIT;
    bool ok;
    if (vm == NULL || block == NULL || receiver == NULL || output == NULL
            || !leel_block_is_alive(block) || !leel_block_is_alive(receiver)) return false;
    contract = leel_block_contract(block);
    if (contract == NULL || contract->input_count == 0
            || vm->size < vm->frame_base || contract->input_count - 1 > vm->size - vm->frame_base) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                      "implicit method has insufficient arguments");
    }
    value.type = LEEL_VALUE_BLOCK;
    value.as.block = receiver;
    if (!leel_vm_push(vm, &value)) return false;
    index = vm->size - contract->input_count;
    value = vm->values[vm->size - 1];
    memmove(&vm->values[index + 1], &vm->values[index],
            (vm->size - index - 1) * sizeof(*vm->values));
    vm->values[index] = value;
    ok = execute_block_depth(vm, block, output, 0, receiver);
    if (!ok) {
        value = vm->values[index];
        memmove(&vm->values[index], &vm->values[index + 1],
                (vm->size - index - 1) * sizeof(*vm->values));
        vm->values[vm->size - 1] = value;
        leel_value_clear(&vm->values[--vm->size]);
    }
    return ok;
}

static bool execute_stack_block_depth(LeelVm *vm, FILE *output, unsigned depth)
{
    LeelValue *snapshot = NULL;
    size_t snapshot_count = 0;
    size_t original_size = vm->size;
    size_t base = vm->frame_base;
    size_t index;
    LeelValue operand;
    bool ok;
    LeelDiagnostic saved;

    if (original_size <= base) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_STACK_UNDERFLOW,
                                      "stack underflow at execute");
    }
    index = --vm->size;
    operand = vm->values[index];
    vm->values[index] = (LeelValue)LEEL_VALUE_INIT;
    if (operand.type != LEEL_VALUE_BLOCK || !leel_block_is_alive(operand.as.block)) {
        leel_vm_set_diagnostic(vm, LEEL_ERROR_TYPE, "execute requires a live Block");
        vm->values[index] = operand;
        vm->size = original_size;
        return false;
    }
    if (operand.as.block->has_contract) {
        ok = execute_block_depth(vm, operand.as.block, output, depth, operand.as.block);
        if (!ok) {
            saved = vm->diagnostic;
            vm->values[index] = operand;
            vm->size = original_size;
            leel_vm_set_position(vm, saved.line, saved.column);
            leel_vm_set_diagnostic(vm, saved.category, saved.message);
            return false;
        }
        leel_value_clear(&operand);
        return true;
    }
    if (original_size - base > SIZE_MAX / sizeof(*snapshot)) {
        vm->values[index] = operand;
        vm->size = original_size;
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_OUT_OF_MEMORY,
                                      "execute stack snapshot is too large");
    }
    snapshot = (LeelValue *)calloc(original_size - base, sizeof(*snapshot));
    if (snapshot == NULL) {
        vm->values[index] = operand;
        vm->size = original_size;
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_OUT_OF_MEMORY,
                                      "unable to snapshot execute stack");
    }
    for (index = base; index < original_size; index++) {
        const LeelValue *value = index + 1 == original_size ? &operand : &vm->values[index];
        if (!leel_value_copy(value, &snapshot[snapshot_count])) {
            clear_values(snapshot, snapshot_count);
            free(snapshot);
            vm->values[original_size - 1] = operand;
            vm->size = original_size;
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_OUT_OF_MEMORY,
                                          "unable to retain execute stack snapshot");
        }
        snapshot_count++;
    }
    ok = execute_block_depth(vm, operand.as.block, output, depth, operand.as.block);
    if (ok) {
        leel_value_clear(&operand);
        clear_values(snapshot, snapshot_count);
        free(snapshot);
    } else {
        saved = vm->diagnostic;
        restore_stack_suffix(vm, base, snapshot, snapshot_count);
        leel_value_clear(&operand);
        free(snapshot);
        leel_vm_set_position(vm, saved.line, saved.column);
        leel_vm_set_diagnostic(vm, saved.category, saved.message);
    }
    return ok;
}

bool leel_execute_stack_block(LeelVm *vm, FILE *output)
{
    if (vm == NULL || output == NULL) return false;
    return execute_stack_block_depth(vm, output, 0);
}
