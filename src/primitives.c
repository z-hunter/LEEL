#include "primitives.h"
#include "file.h"
#include "eval.h"
#include "display.h"

#include <stdlib.h>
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

static bool primitive_move(LeelVm *vm, FILE *output)
{
    LeelValue source = vm->values[vm->size - 2];
    LeelValue target = vm->values[vm->size - 1];
    LeelBlockStatus status;
    (void)output;

    if (source.type != LEEL_VALUE_BLOCK || target.type != LEEL_VALUE_BLOCK
            || !leel_block_is_alive(source.as.block)
            || !leel_block_is_alive(target.as.block)) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_TYPE,
                                      "move requires two live Blocks");
    }
    status = leel_block_move(source.as.block, target.as.block);
    if (status != LEEL_BLOCK_OK) {
        return leel_vm_set_diagnostic(vm,
            status == LEEL_BLOCK_OUT_OF_MEMORY ? LEEL_ERROR_OUT_OF_MEMORY
                                               : LEEL_ERROR_INVALID_ARGUMENT,
            "Block move failed");
    }
    leel_value_clear(&vm->values[vm->size - 1]);
    vm->size--;
    return true;
}

static bool primitive_new(LeelVm *vm, FILE *output)
{
    LeelValue copy = LEEL_VALUE_INIT;
    LeelValue *prototype = &vm->values[vm->size - 1];
    LeelBlockStatus status;
    (void)output;

    if (prototype->type != LEEL_VALUE_BLOCK || !leel_block_is_alive(prototype->as.block)) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_TYPE,
                                      "new-block requires a live Block");
    }
    status = leel_block_clone(prototype->as.block, vm->construction_owner, &copy);
    if (status != LEEL_BLOCK_OK) {
        return leel_vm_set_diagnostic(vm,
            status == LEEL_BLOCK_OUT_OF_MEMORY ? LEEL_ERROR_OUT_OF_MEMORY
                                               : LEEL_ERROR_INVALID_ARGUMENT,
            "Block copy failed");
    }
    leel_value_clear(prototype);
    *prototype = copy;
    return true;
}

static bool file_read_error(LeelVm *vm, LeelFileReadStatus status)
{
    const char *message = status == LEEL_FILE_READ_INVALID_PATH ? "invalid UTF-8 file path"
        : status == LEEL_FILE_READ_INVALID_SOURCE ? "source file contains NUL bytes"
        : status == LEEL_FILE_READ_TOO_LARGE ? "source file exceeds 16 MiB"
        : status == LEEL_FILE_READ_OUT_OF_MEMORY ? "unable to read source file"
        : "unable to open or read source file";
    return leel_vm_set_diagnostic(vm,
        status == LEEL_FILE_READ_OUT_OF_MEMORY ? LEEL_ERROR_OUT_OF_MEMORY : LEEL_ERROR_IO,
        message);
}

static bool primitive_file_read(LeelVm *vm, FILE *output)
{
    const LeelValue *path;
    LeelValue contents = LEEL_VALUE_INIT;
    LeelFileReadStatus status;
    (void)output;

    path = &vm->values[vm->size - 1];
    if (path->type != LEEL_VALUE_STRING) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_TYPE, "file-read requires a String path");
    }
    status = leel_file_read(leel_value_string_bytes(path), leel_value_string_length(path),
                            &contents);
    if (status != LEEL_FILE_READ_OK) {
        return file_read_error(vm, status);
    }
    leel_value_clear(&vm->values[vm->size - 1]);
    vm->values[vm->size - 1] = contents;
    return true;
}

static bool source_argument(LeelVm *vm, LeelValue *source)
{
    if (vm->values[vm->size - 1].type != LEEL_VALUE_STRING) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_TYPE,
                                      "source loader requires a String");
    }
    if (!leel_value_copy(&vm->values[vm->size - 1], source)) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_OUT_OF_MEMORY,
                                      "unable to retain source string");
    }
    return true;
}

static bool loader_error(LeelVm *vm, LeelEvalStatus status, const char *operation)
{
    const LeelDiagnostic *diagnostic = leel_vm_diagnostic(vm);
    if (status == LEEL_EVAL_INCOMPLETE || status == LEEL_EVAL_EXIT
            || diagnostic->category == LEEL_ERROR_NONE) {
        return leel_vm_set_diagnostic(vm,
            status == LEEL_EVAL_INCOMPLETE || status == LEEL_EVAL_EXIT
                ? LEEL_ERROR_INVALID_ARGUMENT : LEEL_ERROR_OUT_OF_MEMORY,
            status == LEEL_EVAL_INCOMPLETE ? "incomplete source" : operation);
    }
    return false;
}

static bool primitive_compile(LeelVm *vm, FILE *output)
{
    LeelValue source = LEEL_VALUE_INIT;
    LeelEvalStatus status;
    bool ok;
    if (!source_argument(vm, &source)) return false;
    status = leel_compile_source(vm, leel_value_string_bytes(&source),
                                 leel_value_string_length(&source), output);
    ok = status == LEEL_EVAL_OK;
    if (ok) leel_value_clear(&vm->values[vm->size - 1]);
    else (void)loader_error(vm, status, "compile failed");
    leel_value_clear(&source);
    if (ok) vm->size--;
    return ok;
}

static bool primitive_build_block(LeelVm *vm, FILE *output)
{
    LeelValue source = LEEL_VALUE_INIT;
    LeelValue imported = LEEL_VALUE_INIT;
    LeelEvalStatus status;
    bool ok;
    if (!source_argument(vm, &source)) return false;
    status = leel_import_source(vm, leel_value_string_bytes(&source),
                                leel_value_string_length(&source), output, &imported);
    ok = status == LEEL_EVAL_OK;
    if (ok) {
        leel_value_clear(&vm->values[vm->size - 1]);
        vm->values[vm->size - 1] = imported;
        imported = (LeelValue)LEEL_VALUE_INIT;
    } else {
        (void)loader_error(vm, status, "build-block failed");
    }
    leel_value_clear(&source);
    leel_value_clear(&imported);
    return ok;
}

typedef struct {
    size_t destination;
    LeelValue replacement;
} InitializedField;

static bool primitive_initialize(LeelVm *vm, FILE *output)
{
    const LeelValue *parameters = &vm->values[vm->size - 2];
    LeelBlock *instance = vm->values[vm->size - 1].as.block;
    InitializedField *fields = NULL;
    size_t field_count = 0;
    size_t index;
    (void)output;

    if (parameters->type != LEEL_VALUE_BLOCK || !leel_block_is_alive(parameters->as.block)
            || vm->values[vm->size - 1].type != LEEL_VALUE_BLOCK
            || !leel_block_is_alive(instance)) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_TYPE,
                                      "initialize requires two live Blocks");
    }
    if (parameters->as.block->named_count != 0) {
        if (parameters->as.block->named_count > SIZE_MAX / sizeof(*fields)) {
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_OUT_OF_MEMORY,
                                          "initialize parameter set is too large");
        }
        fields = (InitializedField *)calloc(parameters->as.block->named_count, sizeof(*fields));
        if (fields == NULL) {
            return leel_vm_set_diagnostic(vm, LEEL_ERROR_OUT_OF_MEMORY,
                                          "unable to prepare initialize fields");
        }
    }
    for (index = 0; index < parameters->as.block->named_count; index++) {
        const LeelNamedValue *parameter = &parameters->as.block->named[index];
        LeelBlockSlotRef destination;
        LeelValue current = LEEL_VALUE_INIT;
        LeelBlockStatus status;
        if (!parameter->visible) continue;
        status = leel_block_find_name(instance, parameter->name, &destination);
        if (status != LEEL_BLOCK_OK) {
            leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                   "initialize names an unknown field");
            goto fail;
        }
        status = leel_block_read(instance, destination, &current);
        if (status != LEEL_BLOCK_OK || (current.type != LEEL_VALUE_INT
                && current.type != LEEL_VALUE_STRING) || current.type != parameter->value.type) {
            leel_value_clear(&current);
            leel_vm_set_diagnostic(vm, LEEL_ERROR_TYPE,
                                   "initialize field type is incompatible or immutable");
            goto fail;
        }
        leel_value_clear(&current);
        fields[field_count].destination = destination.index;
        if (!leel_value_copy_for_slot(&parameter->value, &fields[field_count].replacement)) {
            leel_vm_set_diagnostic(vm, LEEL_ERROR_OUT_OF_MEMORY,
                                   "unable to retain initialize field");
            goto fail;
        }
        field_count++;
    }
    for (index = 0; index < field_count; index++) {
        LeelValue *destination = &instance->named[fields[index].destination].value;
        leel_value_clear(destination);
        *destination = fields[index].replacement;
        fields[index].replacement = (LeelValue)LEEL_VALUE_INIT;
    }
    free(fields);
    leel_value_clear(&vm->values[vm->size - 2]);
    vm->values[vm->size - 2] = vm->values[vm->size - 1];
    vm->values[vm->size - 1] = (LeelValue)LEEL_VALUE_INIT;
    vm->size--;
    return true;

fail:
    for (index = 0; index < field_count; index++) leel_value_clear(&fields[index].replacement);
    free(fields);
    return false;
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
                    LEEL_PRIMITIVE_TYPE_ANY, LEEL_PRIMITIVE_TYPE_ANY), primitive_see },
    { "move-block", EFFECT(2, 1, LEEL_PRIMITIVE_TYPE_BLOCK, LEEL_PRIMITIVE_TYPE_BLOCK,
                            LEEL_PRIMITIVE_TYPE_BLOCK, LEEL_PRIMITIVE_TYPE_ANY), primitive_move },
    { "new-block", EFFECT(1, 1, LEEL_PRIMITIVE_TYPE_BLOCK, LEEL_PRIMITIVE_TYPE_ANY,
                           LEEL_PRIMITIVE_TYPE_BLOCK, LEEL_PRIMITIVE_TYPE_ANY), primitive_new },
    { "initialize-block", EFFECT(2, 1, LEEL_PRIMITIVE_TYPE_BLOCK, LEEL_PRIMITIVE_TYPE_BLOCK,
                                 LEEL_PRIMITIVE_TYPE_BLOCK, LEEL_PRIMITIVE_TYPE_ANY),
      primitive_initialize },
    { "file-read", EFFECT(1, 1, LEEL_PRIMITIVE_TYPE_STRING, LEEL_PRIMITIVE_TYPE_ANY,
                           LEEL_PRIMITIVE_TYPE_STRING, LEEL_PRIMITIVE_TYPE_ANY),
      primitive_file_read },
    { "compile", EFFECT(1, 0, LEEL_PRIMITIVE_TYPE_STRING, LEEL_PRIMITIVE_TYPE_ANY,
                         LEEL_PRIMITIVE_TYPE_ANY, LEEL_PRIMITIVE_TYPE_ANY), primitive_compile },
    { "build-block", EFFECT(1, 1, LEEL_PRIMITIVE_TYPE_STRING, LEEL_PRIMITIVE_TYPE_ANY,
                             LEEL_PRIMITIVE_TYPE_BLOCK, LEEL_PRIMITIVE_TYPE_ANY),
      primitive_build_block }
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
                || (type == LEEL_PRIMITIVE_TYPE_BLOCK && actual != LEEL_VALUE_BLOCK)
                || (type == LEEL_PRIMITIVE_TYPE_STRING && actual != LEEL_VALUE_STRING)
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
