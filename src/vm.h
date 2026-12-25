#ifndef LEEL_VM_H
#define LEEL_VM_H

#include "block.h"

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    LEEL_ERROR_NONE = 0,
    LEEL_ERROR_INVALID_ARGUMENT,
    LEEL_ERROR_OUT_OF_MEMORY,
    LEEL_ERROR_STACK_UNDERFLOW,
    LEEL_ERROR_UNKNOWN_PRIMITIVE,
    LEEL_ERROR_TYPE,
    LEEL_ERROR_INTEGER_OVERFLOW,
    LEEL_ERROR_DIVIDE_BY_ZERO,
    LEEL_ERROR_IO
} LeelErrorCategory;

typedef struct {
    LeelErrorCategory category;
    const char *message;
    bool has_position;
    size_t line;
    size_t column;
    char context[64];
} LeelDiagnostic;

typedef struct LeelVm {
    LeelBlock root;
    /* RHS evaluation sets the owner used by allocation words such as block.new. */
    LeelBlock *construction_owner;
    LeelBlock *current_self;
    size_t loader_depth;
    LeelValue *values;
    size_t size;
    size_t capacity;
    size_t frame_base;
    size_t line;
    size_t column;
    LeelDiagnostic diagnostic;
} LeelVm;

void leel_vm_init(LeelVm *vm);
void leel_vm_destroy(LeelVm *vm);
void leel_vm_set_position(LeelVm *vm, size_t line, size_t column);
void leel_vm_set_context(LeelVm *vm, const void *bytes, size_t length);
bool leel_vm_set_diagnostic(LeelVm *vm, LeelErrorCategory category, const char *message);
const LeelDiagnostic *leel_vm_diagnostic(const LeelVm *vm);
size_t leel_vm_stack_size(const LeelVm *vm);
/* push and peek retain a value; pop transfers it into an empty output. */
bool leel_vm_push(LeelVm *vm, const LeelValue *value);
bool leel_vm_pop(LeelVm *vm, LeelValue *out);
bool leel_vm_peek(LeelVm *vm, size_t depth, LeelValue *out);
bool leel_vm_dup(LeelVm *vm);
bool leel_vm_drop(LeelVm *vm);
bool leel_vm_swap(LeelVm *vm);
/* The frame base protects caller values; input_count exposes only this call's inputs. */
bool leel_vm_enter_frame(LeelVm *vm, size_t input_count, size_t *previous_base);
bool leel_vm_leave_frame(LeelVm *vm, size_t previous_base);

#endif
