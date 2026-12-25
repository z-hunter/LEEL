#include "vm.h"
#include "storage.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static bool set_diagnostic(LeelVm *vm, LeelErrorCategory category, const char *message)
{
    vm->diagnostic.category = category;
    vm->diagnostic.message = message;
    vm->diagnostic.has_position = vm->line != 0 || vm->column != 0;
    vm->diagnostic.line = vm->line;
    vm->diagnostic.column = vm->column;
    return category == LEEL_ERROR_NONE;
}

bool leel_vm_set_diagnostic(LeelVm *vm, LeelErrorCategory category, const char *message)
{
    return vm != NULL && set_diagnostic(vm, category, message);
}

static bool reserve(LeelVm *vm, size_t needed)
{
    void *values;
    size_t capacity;

    if (!leel_storage_reserve(vm->values, vm->capacity, needed, sizeof(*vm->values),
                              &values, &capacity)) {
        return set_diagnostic(vm, LEEL_ERROR_OUT_OF_MEMORY, "unable to grow stack");
    }
    vm->values = values;
    vm->capacity = capacity;
    return true;
}

static bool require_depth(LeelVm *vm, size_t count)
{
    if (vm->size < vm->frame_base || count > vm->size - vm->frame_base) {
        return set_diagnostic(vm, LEEL_ERROR_STACK_UNDERFLOW, "stack underflow");
    }
    return true;
}

static bool push_copy(LeelVm *vm, const LeelValue *value)
{
    LeelValue copy = LEEL_VALUE_INIT;

    if (vm->size == SIZE_MAX) {
        return set_diagnostic(vm, LEEL_ERROR_OUT_OF_MEMORY, "stack capacity overflow");
    }
    /* Copy first because value may point into the stack buffer that growth moves. */
    if (!leel_value_copy_for_stack(value, &copy)) {
        return set_diagnostic(vm, LEEL_ERROR_OUT_OF_MEMORY, "unable to retain value");
    }
    if (!reserve(vm, vm->size + 1)) {
        leel_value_clear(&copy);
        return false;
    }
    vm->values[vm->size++] = copy;
    return true;
}

void leel_vm_init(LeelVm *vm)
{
    LeelBlockStatus status;

    if (vm == NULL) {
        return;
    }
    *vm = (LeelVm){0};
    vm->diagnostic.message = "";
    status = leel_block_init(&vm->root, 0);
    if (status != LEEL_BLOCK_OK) {
        vm->diagnostic.category = LEEL_ERROR_OUT_OF_MEMORY;
        vm->diagnostic.message = "unable to initialize Root";
    } else {
        vm->construction_owner = &vm->root;
    }
}

void leel_vm_destroy(LeelVm *vm)
{
    size_t index;

    if (vm == NULL) {
        return;
    }
    for (index = 0; index < vm->size; index++) {
        leel_value_clear(&vm->values[index]);
    }
    leel_block_destroy(&vm->root);
    free(vm->values);
    *vm = (LeelVm){0};
    vm->diagnostic.message = "";
}

void leel_vm_set_position(LeelVm *vm, size_t line, size_t column)
{
    if (vm != NULL) {
        vm->line = line;
        vm->column = column;
    }
}

void leel_vm_set_context(LeelVm *vm, const void *bytes, size_t length)
{
    const unsigned char *source = (const unsigned char *)bytes;
    size_t index;
    size_t count;

    if (vm == NULL) return;
    memset(vm->diagnostic.context, 0, sizeof(vm->diagnostic.context));
    count = length < sizeof(vm->diagnostic.context) - 1
        ? length : sizeof(vm->diagnostic.context) - 1;
    for (index = 0; index < count && source != NULL; index++) {
        unsigned char byte = source[index];
        vm->diagnostic.context[index] = byte >= 32 && byte <= 126 ? (char)byte : '?';
    }
}

const LeelDiagnostic *leel_vm_diagnostic(const LeelVm *vm)
{
    return vm == NULL ? NULL : &vm->diagnostic;
}

size_t leel_vm_stack_size(const LeelVm *vm)
{
    return vm == NULL ? 0 : vm->size;
}

bool leel_vm_push(LeelVm *vm, const LeelValue *value)
{
    if (vm == NULL || value == NULL || value->type == LEEL_VALUE_NONE) {
        return vm != NULL ? set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT, "invalid value") : false;
    }
    set_diagnostic(vm, LEEL_ERROR_NONE, "");
    return push_copy(vm, value);
}

bool leel_vm_pop(LeelVm *vm, LeelValue *out)
{
    if (vm == NULL) {
        return false;
    }
    set_diagnostic(vm, LEEL_ERROR_NONE, "");
    if (out == NULL || out->type != LEEL_VALUE_NONE) {
        return set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT, "pop output must be empty");
    }
    if (!require_depth(vm, 1)) {
        return false;
    }
    vm->size--;
    *out = vm->values[vm->size];
    vm->values[vm->size] = (LeelValue)LEEL_VALUE_INIT;
    return true;
}

bool leel_vm_peek(LeelVm *vm, size_t depth, LeelValue *out)
{
    if (vm == NULL) {
        return false;
    }
    set_diagnostic(vm, LEEL_ERROR_NONE, "");
    if (out == NULL || out->type != LEEL_VALUE_NONE) {
        return set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT, "peek output must be empty");
    }
    if (depth == SIZE_MAX) {
        return set_diagnostic(vm, LEEL_ERROR_STACK_UNDERFLOW, "stack underflow");
    }
    if (!require_depth(vm, depth + 1)) {
        return false;
    }
    if (!leel_value_copy(&vm->values[vm->size - depth - 1], out)) {
        return set_diagnostic(vm, LEEL_ERROR_OUT_OF_MEMORY, "unable to retain value");
    }
    return true;
}

bool leel_vm_dup(LeelVm *vm)
{
    if (vm == NULL) {
        return false;
    }
    set_diagnostic(vm, LEEL_ERROR_NONE, "");
    if (!require_depth(vm, 1)) {
        return false;
    }
    return push_copy(vm, &vm->values[vm->size - 1]);
}

bool leel_vm_drop(LeelVm *vm)
{
    if (vm == NULL) {
        return false;
    }
    set_diagnostic(vm, LEEL_ERROR_NONE, "");
    if (!require_depth(vm, 1)) {
        return false;
    }
    leel_value_clear(&vm->values[--vm->size]);
    return true;
}

bool leel_vm_swap(LeelVm *vm)
{
    LeelValue temporary;

    if (vm == NULL) {
        return false;
    }
    set_diagnostic(vm, LEEL_ERROR_NONE, "");
    if (!require_depth(vm, 2)) {
        return false;
    }
    temporary = vm->values[vm->size - 1];
    vm->values[vm->size - 1] = vm->values[vm->size - 2];
    vm->values[vm->size - 2] = temporary;
    return true;
}

bool leel_vm_enter_frame(LeelVm *vm, size_t input_count, size_t *previous_base)
{
    if (vm == NULL) {
        return false;
    }
    set_diagnostic(vm, LEEL_ERROR_NONE, "");
    if (previous_base == NULL) {
        return set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT, "frame output is required");
    }
    if (vm->size < vm->frame_base) {
        return set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT, "invalid current frame boundary");
    }
    if (input_count > vm->size - vm->frame_base) {
        return set_diagnostic(vm, LEEL_ERROR_STACK_UNDERFLOW, "not enough frame inputs");
    }
    *previous_base = vm->frame_base;
    vm->frame_base = vm->size - input_count;
    return true;
}

bool leel_vm_leave_frame(LeelVm *vm, size_t previous_base)
{
    if (vm == NULL) {
        return false;
    }
    set_diagnostic(vm, LEEL_ERROR_NONE, "");
    if (previous_base > vm->frame_base || previous_base > vm->size) {
        return set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT, "invalid frame boundary");
    }
    vm->frame_base = previous_base;
    return true;
}
