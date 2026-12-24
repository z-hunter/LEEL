#include "primitives.h"
#include "display.h"

#include <string.h>

#define EFFECT(in_count, out_count, in1, in2, out1, out2) \
    { in_count, out_count, { in1, in2 }, { out1, out2 } }

static bool primitive_dup(LeelVm *vm, FILE *output)
{
    (void)output;
    return leel_vm_dup(vm);
}

static bool primitive_drop(LeelVm *vm, FILE *output)
{
    (void)output;
    return leel_vm_drop(vm);
}

static bool primitive_swap(LeelVm *vm, FILE *output)
{
    (void)output;
    return leel_vm_swap(vm);
}

typedef enum {
    ARITHMETIC_ADD,
    ARITHMETIC_SUBTRACT,
    ARITHMETIC_MULTIPLY,
    ARITHMETIC_DIVIDE
} ArithmeticOperation;

static bool arithmetic_error(LeelVm *vm)
{
    return leel_vm_set_diagnostic(vm, LEEL_ERROR_INTEGER_OVERFLOW, "integer overflow");
}

static bool arithmetic(LeelVm *vm, ArithmeticOperation operation)
{
    int64_t left = vm->values[vm->size - 2].as.integer;
    int64_t right = vm->values[vm->size - 1].as.integer;
    int64_t result;

    switch (operation) {
    case ARITHMETIC_ADD:
        if ((right > 0 && left > INT64_MAX - right)
                || (right < 0 && left < INT64_MIN - right)) {
            return arithmetic_error(vm);
        }
        result = left + right;
        break;
    case ARITHMETIC_SUBTRACT:
        if ((right < 0 && left > INT64_MAX + right)
                || (right > 0 && left < INT64_MIN + right)) {
            return arithmetic_error(vm);
        }
        result = left - right;
        break;
    case ARITHMETIC_MULTIPLY:
        if (left == 0 || right == 0) {
            result = 0;
        } else if ((left == INT64_MIN && right == -1)
                || (right == INT64_MIN && left == -1)
                || (left > 0 && right > 0 && left > INT64_MAX / right)
                || (left > 0 && right < 0 && right < INT64_MIN / left)
                || (left < 0 && right > 0 && left < INT64_MIN / right)
                || (left < 0 && right < 0 && left < INT64_MAX / right)) {
            return arithmetic_error(vm);
        } else {
            result = left * right;
        }
        break;
    case ARITHMETIC_DIVIDE:
        if (right == 0) {
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_DIVIDE_BY_ZERO, "division by zero");
        }
        if (left == INT64_MIN && right == -1) {
            return arithmetic_error(vm);
        }
        result = left / right;
        break;
    default:
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT, "invalid arithmetic operation");
    }

    /* Two validated operands are removed first, so the int result fits the existing stack capacity. */
    vm->values[vm->size - 2] = leel_value_int(result);
    leel_value_clear(&vm->values[--vm->size]);
    return true;
}

static bool primitive_add(LeelVm *vm, FILE *output)
{
    (void)output;
    return arithmetic(vm, ARITHMETIC_ADD);
}

static bool primitive_subtract(LeelVm *vm, FILE *output)
{
    (void)output;
    return arithmetic(vm, ARITHMETIC_SUBTRACT);
}

static bool primitive_multiply(LeelVm *vm, FILE *output)
{
    (void)output;
    return arithmetic(vm, ARITHMETIC_MULTIPLY);
}

static bool primitive_divide(LeelVm *vm, FILE *output)
{
    (void)output;
    return arithmetic(vm, ARITHMETIC_DIVIDE);
}

static bool primitive_print(LeelVm *vm, FILE *output)
{
    if (output == NULL) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT, "print requires an output stream");
    }
    if (!leel_display_print_value(output, &vm->values[vm->size - 1])) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_IO, "output error");
    }
    return leel_vm_drop(vm);
}

static bool primitive_stack(LeelVm *vm, FILE *output)
{
    if (output == NULL) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                      ".s requires an output stream");
    }
    return leel_display_stack(output, vm)
        || leel_vm_set_diagnostic(vm, LEEL_ERROR_IO, "output error");
}

static bool primitive_words(LeelVm *vm, FILE *output)
{
    if (output == NULL) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                      "words requires an output stream");
    }
    return leel_display_words(output, vm)
        || leel_vm_set_diagnostic(vm, LEEL_ERROR_IO, "output error");
}

static bool primitive_see(LeelVm *vm, FILE *output)
{
    if (output == NULL) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                      "see requires an output stream");
    }
    if (!leel_display_see(output, vm, &vm->values[vm->size - 1])) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_IO, "inspection output error");
    }
    return leel_vm_drop(vm);
}

static const LeelPrimitive primitives[] = {
    { "dup", EFFECT(1, 2, LEEL_PRIMITIVE_TYPE_T, LEEL_PRIMITIVE_TYPE_ANY,
                    LEEL_PRIMITIVE_TYPE_T, LEEL_PRIMITIVE_TYPE_T), primitive_dup },
    { "drop", EFFECT(1, 0, LEEL_PRIMITIVE_TYPE_T, LEEL_PRIMITIVE_TYPE_ANY,
                     LEEL_PRIMITIVE_TYPE_ANY, LEEL_PRIMITIVE_TYPE_ANY), primitive_drop },
    { "swap", EFFECT(2, 2, LEEL_PRIMITIVE_TYPE_T, LEEL_PRIMITIVE_TYPE_U,
                     LEEL_PRIMITIVE_TYPE_U, LEEL_PRIMITIVE_TYPE_T), primitive_swap },
    { "+", EFFECT(2, 1, LEEL_PRIMITIVE_TYPE_INT, LEEL_PRIMITIVE_TYPE_INT,
                  LEEL_PRIMITIVE_TYPE_INT, LEEL_PRIMITIVE_TYPE_ANY), primitive_add },
    { "-", EFFECT(2, 1, LEEL_PRIMITIVE_TYPE_INT, LEEL_PRIMITIVE_TYPE_INT,
                  LEEL_PRIMITIVE_TYPE_INT, LEEL_PRIMITIVE_TYPE_ANY), primitive_subtract },
    { "*", EFFECT(2, 1, LEEL_PRIMITIVE_TYPE_INT, LEEL_PRIMITIVE_TYPE_INT,
                  LEEL_PRIMITIVE_TYPE_INT, LEEL_PRIMITIVE_TYPE_ANY), primitive_multiply },
    { "/", EFFECT(2, 1, LEEL_PRIMITIVE_TYPE_INT, LEEL_PRIMITIVE_TYPE_INT,
                  LEEL_PRIMITIVE_TYPE_INT, LEEL_PRIMITIVE_TYPE_ANY), primitive_divide },
    { "print", EFFECT(1, 0, LEEL_PRIMITIVE_TYPE_T, LEEL_PRIMITIVE_TYPE_ANY,
                      LEEL_PRIMITIVE_TYPE_ANY, LEEL_PRIMITIVE_TYPE_ANY), primitive_print },
    { ".s", EFFECT(0, 0, LEEL_PRIMITIVE_TYPE_ANY, LEEL_PRIMITIVE_TYPE_ANY,
                   LEEL_PRIMITIVE_TYPE_ANY, LEEL_PRIMITIVE_TYPE_ANY), primitive_stack },
    { "words", EFFECT(0, 0, LEEL_PRIMITIVE_TYPE_ANY, LEEL_PRIMITIVE_TYPE_ANY,
                       LEEL_PRIMITIVE_TYPE_ANY, LEEL_PRIMITIVE_TYPE_ANY), primitive_words },
    { "see", EFFECT(1, 0, LEEL_PRIMITIVE_TYPE_BLOCK_OR_CODE, LEEL_PRIMITIVE_TYPE_ANY,
                    LEEL_PRIMITIVE_TYPE_ANY, LEEL_PRIMITIVE_TYPE_ANY), primitive_see }
};

const LeelPrimitive *leel_primitive_table(size_t *count)
{
    if (count != NULL) {
        *count = sizeof(primitives) / sizeof(primitives[0]);
    }
    return primitives;
}

const LeelPrimitive *leel_primitive_find(const char *name)
{
    size_t index;

    if (name == NULL) {
        return NULL;
    }
    for (index = 0; index < sizeof(primitives) / sizeof(primitives[0]); index++) {
        if (strcmp(primitives[index].name, name) == 0) {
            return &primitives[index];
        }
    }
    return NULL;
}

static bool check_effect(LeelVm *vm, const LeelPrimitiveEffect *effect)
{
    LeelValueType variable_t = LEEL_VALUE_NONE;
    LeelValueType variable_u = LEEL_VALUE_NONE;
    size_t start;
    size_t index;

    if (vm->size < vm->frame_base || effect->input_count > vm->size - vm->frame_base) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_STACK_UNDERFLOW, "stack underflow");
    }
    start = vm->size - effect->input_count;
    for (index = 0; index < effect->input_count; index++) {
        LeelPrimitiveType type = effect->inputs[index];
        LeelValueType actual = vm->values[start + index].type;
        LeelValueType *variable = type == LEEL_PRIMITIVE_TYPE_T ? &variable_t
            : type == LEEL_PRIMITIVE_TYPE_U ? &variable_u : NULL;

        if ((type == LEEL_PRIMITIVE_TYPE_INT && actual != LEEL_VALUE_INT)
                || (type == LEEL_PRIMITIVE_TYPE_BLOCK_OR_CODE
                    && actual != LEEL_VALUE_BLOCK && actual != LEEL_VALUE_CODE)
                || (variable != NULL && *variable != LEEL_VALUE_NONE && *variable != actual)) {
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_TYPE, "primitive argument type mismatch");
        }
        if (variable != NULL) {
            *variable = actual;
        }
    }
    return true;
}

bool leel_primitive_execute(LeelVm *vm, const char *name, FILE *output)
{
    const LeelPrimitive *primitive;

    if (vm == NULL || name == NULL) {
        return vm != NULL
            ? leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT, "primitive name is required") : false;
    }
    leel_vm_set_diagnostic(vm, LEEL_ERROR_NONE, "");
    primitive = leel_primitive_find(name);
    if (primitive == NULL) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_UNKNOWN_PRIMITIVE, "unknown primitive");
    }
    if (!check_effect(vm, &primitive->effect)) {
        return false;
    }
    return primitive->handler(vm, output);
}

#undef EFFECT
