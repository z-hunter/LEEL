#include "display.h"

#include "primitives.h"

#include <stdarg.h>
#include <string.h>

#define DISPLAY_LIMIT 64U
#define DISPLAY_STRING_LIMIT 128U

static bool out(FILE *stream, const char *format, ...)
{
    va_list arguments;
    int result;
    va_start(arguments, format);
    result = vfprintf(stream, format, arguments);
    va_end(arguments);
    return result >= 0;
}

static const char *type_name(LeelValueType type)
{
    switch (type) {
    case LEEL_VALUE_INT: return "int";
    case LEEL_VALUE_STRING: return "string";
    case LEEL_VALUE_BLOCK: return "Block";
    case LEEL_VALUE_CODE: return "Code";
    default: return "none";
    }
}

static const char *primitive_type_name(LeelPrimitiveType type)
{
    switch (type) {
    case LEEL_PRIMITIVE_TYPE_INT: return "int";
    case LEEL_PRIMITIVE_TYPE_T: return "T";
    case LEEL_PRIMITIVE_TYPE_U: return "U";
    case LEEL_PRIMITIVE_TYPE_BLOCK_OR_CODE: return "Block|Code";
    case LEEL_PRIMITIVE_TYPE_BLOCK: return "Block";
    case LEEL_PRIMITIVE_TYPE_STRING: return "String";
    default: return "?";
    }
}

static bool display_primitive_effect(FILE *output, const LeelPrimitive *primitive)
{
    size_t index;
    if (!out(output, "  %s: (", primitive->name)) return false;
    for (index = 0; index < primitive->effect.input_count; index++) {
        if (!out(output, " %s", primitive_type_name(primitive->effect.inputs[index]))) return false;
    }
    if (fputs(" --", output) == EOF) return false;
    for (index = 0; index < primitive->effect.output_count; index++) {
        if (!out(output, " %s", primitive_type_name(primitive->effect.outputs[index]))) return false;
    }
    return fputs(" )\n", output) != EOF;
}

static bool display_code(FILE *stream, const LeelVm *vm, const LeelCode *code,
                         const LeelBlock *context)
{
    const LeelPrimitive *primitives;
    size_t count;
    LeelBlock *owner;
    LeelBlockStatus status;
    const char *operation;

    primitives = leel_primitive_table(&count);
    switch (code->opcode) {
    case LEEL_CODE_PRIMITIVE:
    case LEEL_CODE_REF_PRIMITIVE:
        if (code->operand >= (uint64_t)count) {
            return out(stream, "Code{invalid primitive %llu}",
                       (unsigned long long)code->operand);
        }
        operation = code->opcode == LEEL_CODE_PRIMITIVE ? "PRIMITIVE" : "REF_PRIMITIVE";
        return out(stream, "Code{%s %s}", operation, primitives[(size_t)code->operand].name);
    case LEEL_CODE_EXECUTE:
        return out(stream, "Code{EXECUTE}");
    case LEEL_CODE_READ_LOCAL:
        if (context != NULL && context->has_contract
                && code->operand < (uint64_t)context->contract.input_count) {
            const char *name = context->contract.inputs[(size_t)code->operand].name;
            if (name != NULL) return out(stream, "Code{READ_LOCAL %s}", name);
        }
        return out(stream, "Code{READ_LOCAL input[%llu]}", (unsigned long long)code->operand);
    case LEEL_CODE_READ_LOCAL_FIELD:
    {
        const char *input_name = NULL;
        if (context != NULL && context->has_contract
                && code->operand < (uint64_t)context->contract.input_count) {
            input_name = context->contract.inputs[(size_t)code->operand].name;
        }
        if (code->slot_kind == LEEL_BLOCK_SLOT_NAMED && code->key != NULL) {
            LeelValue key = LEEL_VALUE_INIT;
            key.type = LEEL_VALUE_STRING;
            key.as.string = code->key;
            return input_name != NULL
                ? out(stream, "Code{READ_LOCAL_FIELD %s.%s}", input_name,
                      (const char *)leel_value_string_bytes(&key))
                : out(stream, "Code{READ_LOCAL_FIELD input[%llu].%s}",
                      (unsigned long long)code->operand,
                      (const char *)leel_value_string_bytes(&key));
        }
        if (code->slot_kind == LEEL_BLOCK_SLOT_NUMERIC) {
            return input_name != NULL
                ? out(stream, "Code{READ_LOCAL_FIELD %s[%llu]}", input_name,
                      (unsigned long long)code->slot_index)
                : out(stream, "Code{READ_LOCAL_FIELD input[%llu][%llu]}",
                      (unsigned long long)code->operand,
                      (unsigned long long)code->slot_index);
        }
        return out(stream, "Code{READ_LOCAL_FIELD invalid-field}");
    }
    case LEEL_CODE_READ_SLOT: operation = "READ_SLOT"; break;
    case LEEL_CODE_REF_SLOT: operation = "REF_SLOT"; break;
    case LEEL_CODE_WRITE_SLOT: operation = "WRITE_SLOT"; break;
    case LEEL_CODE_CALL_SLOT: operation = "CALL_SLOT"; break;
    case LEEL_CODE_CALL_METHOD: operation = "CALL_METHOD"; break;
    case LEEL_CODE_CALL_STANDARD_METHOD: operation = "CALL_STANDARD_METHOD"; break;
    case LEEL_CODE_CALL_IMPLICIT_METHOD: operation = "CALL_IMPLICIT_METHOD"; break;
    case LEEL_CODE_READ_SELF:
        return out(stream, "Code{SELF}");
    case LEEL_CODE_READ_SELF_SLOT: operation = "SELF_READ_SLOT"; break;
    case LEEL_CODE_WRITE_SELF_SLOT: operation = "SELF_WRITE_SLOT"; break;
    default:
        return out(stream, "Code{invalid opcode %u}", (unsigned)code->opcode);
    }
    status = leel_block_resolve_id((LeelBlock *)&vm->root, code->operand, &owner);
    if (status != LEEL_BLOCK_OK) {
        return out(stream, "Code{%s invalid-owner#%llu}", operation,
                   (unsigned long long)code->operand);
    }
    if (code->slot_kind == LEEL_BLOCK_SLOT_NAMED) {
        if (code->slot_index >= owner->named_count) {
            return out(stream, "Code{%s Block#%llu invalid-name[%llu]}", operation,
                       (unsigned long long)owner->id, (unsigned long long)code->slot_index);
        }
        return out(stream, "Code{%s Block#%llu.%s}", operation,
                   (unsigned long long)owner->id, owner->named[code->slot_index].name);
    }
    if (code->slot_kind == LEEL_BLOCK_SLOT_NUMERIC) {
        if (code->slot_index >= owner->numeric_count) {
            return out(stream, "Code{%s Block#%llu invalid-index[%llu]}", operation,
                       (unsigned long long)owner->id, (unsigned long long)code->slot_index + 1U);
        }
        return out(stream, "Code{%s Block#%llu[%llu]}", operation,
                   (unsigned long long)owner->id, (unsigned long long)code->slot_index + 1U);
    }
    return out(stream, "Code{%s invalid-slot-kind %u}", operation, (unsigned)code->slot_kind);
}

static bool display_value(FILE *stream, const LeelVm *vm, const LeelValue *value,
                          bool inspect, const LeelBlock *context)
{
    size_t index;
    size_t length;
    const unsigned char *bytes;

    switch (value->type) {
    case LEEL_VALUE_INT:
        return inspect ? out(stream, "int %lld", (long long)value->as.integer)
                       : out(stream, "%lld", (long long)value->as.integer);
    case LEEL_VALUE_STRING:
        if (!inspect) {
            length = leel_value_string_length(value);
            bytes = leel_value_string_bytes(value);
            return length == 0 || fwrite(bytes, 1, length, stream) == length;
        }
        bytes = leel_value_string_bytes(value);
        length = leel_value_string_length(value);
        if (fputc('"', stream) == EOF) return false;
        for (index = 0; index < length && index < DISPLAY_STRING_LIMIT; index++) {
            unsigned char byte = bytes[index];
            if (byte == (unsigned char)'"' || byte == (unsigned char)'\\') {
                if (fputc('\\', stream) == EOF || fputc(byte, stream) == EOF) return false;
            } else if (byte == (unsigned char)'\n') {
                if (fputs("\\n", stream) == EOF) return false;
            } else if (byte == (unsigned char)'\r') {
                if (fputs("\\r", stream) == EOF) return false;
            } else if (byte == (unsigned char)'\t') {
                if (fputs("\\t", stream) == EOF) return false;
            } else if (byte >= 32 && byte <= 126) {
                if (fputc(byte, stream) == EOF) return false;
            } else if (!out(stream, "\\x%02X", (unsigned)byte)) {
                return false;
            }
        }
        if (length > DISPLAY_STRING_LIMIT
                && !out(stream, "...+%llu bytes", (unsigned long long)(length - DISPLAY_STRING_LIMIT))) {
            return false;
        }
        return fputc('"', stream) != EOF;
    case LEEL_VALUE_BLOCK:
        if (value->as.block == NULL || !leel_block_is_alive(value->as.block)) {
            return fputs(inspect ? "Block invalid" : "<Block invalid>", stream) != EOF;
        }
        return inspect ? out(stream, "Block#%llu", (unsigned long long)value->as.block->id)
                       : fputs("<Block>", stream) != EOF;
    case LEEL_VALUE_CODE:
        if (inspect) return display_code(stream, vm, &value->as.code, context);
        return fputs("<Code>", stream) != EOF;
    default:
        return fputs(inspect ? "none" : "<none>", stream) != EOF;
    }
}

bool leel_display_print_value(FILE *output, const LeelValue *value)
{
    return output != NULL && value != NULL && display_value(output, NULL, value, false, NULL)
        && fputc('\n', output) != EOF;
}

static bool display_contract(FILE *output, const LeelContract *contract)
{
    size_t index;
    if (fputs("( ", output) == EOF) return false;
    for (index = 0; index < contract->input_count; index++) {
        if (index != 0 && fputc(' ', output) == EOF) return false;
        if (contract->inputs[index].name != NULL
                && !out(output, "%s:", contract->inputs[index].name)) return false;
        if (fputs(type_name(contract->inputs[index].type), output) == EOF) return false;
    }
    if (fputs(" --", output) == EOF) return false;
    for (index = 0; index < contract->output_count; index++) {
        if (!out(output, " %s", type_name(contract->outputs[index]))) return false;
    }
    return fputs(" )", output) != EOF;
}

bool leel_display_stack(FILE *output, const LeelVm *vm)
{
    size_t index;
    if (output == NULL || vm == NULL || vm->size < vm->frame_base) return false;
    if (fputs("stack: [", output) == EOF) return false;
    for (index = vm->frame_base; index < vm->size; index++) {
        if (index != vm->frame_base && fputs(", ", output) == EOF) return false;
        if (!display_value(output, vm, &vm->values[index], true, NULL)) return false;
    }
    return fputs("]\n", output) != EOF;
}

bool leel_display_words(FILE *output, const LeelVm *vm)
{
    size_t index;
    size_t count;
    size_t shown;
    size_t visible_count;
    size_t primitive_count;
    const LeelPrimitive *primitives;
    if (output == NULL || vm == NULL) return false;
    if (fputs("Root:\n", output) == EOF) return false;
    primitives = leel_primitive_table(&primitive_count);
    count = primitive_count < DISPLAY_LIMIT ? primitive_count : DISPLAY_LIMIT;
    for (index = 0; index < count; index++) {
        if (!display_primitive_effect(output, &primitives[index])) return false;
    }
    if (primitive_count > count
            && !out(output, "  ... %llu more built-ins\n",
                    (unsigned long long)(primitive_count - count))) return false;
    shown = 0;
    visible_count = 0;
    for (index = 0; index < vm->root.named_count; index++) {
        const LeelNamedValue *named = &vm->root.named[index];
        const LeelContract *contract = named->value.type == LEEL_VALUE_BLOCK
            && named->value.as.block != NULL
            && leel_block_is_alive(named->value.as.block)
            ? leel_block_contract(named->value.as.block) : NULL;
        if (!named->visible) continue;
        visible_count++;
        if (shown == DISPLAY_LIMIT) continue;
        if (!out(output, "  %s: ", named->name)) return false;
        if (contract != NULL) {
            if (!out(output, "Block#%llu ", (unsigned long long)named->value.as.block->id)
                    || !display_contract(output, contract)) return false;
        } else if (named->value.type == LEEL_VALUE_BLOCK
                && named->value.as.block != NULL
                && leel_block_is_alive(named->value.as.block)) {
            if (!out(output, "Block#%llu (no contract)",
                     (unsigned long long)named->value.as.block->id)) return false;
        } else if (!display_value(output, vm, &named->value, true, NULL)) {
            return false;
        }
        if (fputc('\n', output) == EOF) return false;
        shown++;
    }
    if (visible_count > shown
            && !out(output, "  ... %llu more\n",
                    (unsigned long long)(visible_count - shown))) return false;
    return true;
}

static bool display_named_fields(FILE *output, const LeelVm *vm, const LeelBlock *owner,
                                 size_t indent, unsigned depth)
{
    size_t index;
    size_t shown = 0;
    size_t visible = 0;

    for (index = 0; index < owner->named_count; index++) {
        const LeelNamedValue *named = &owner->named[index];
        size_t spaces;
        if (!named->visible) continue;
        visible++;
        if (shown == DISPLAY_LIMIT) continue;
        for (spaces = 0; spaces < indent; spaces++) {
            if (fputc(' ', output) == EOF) return false;
        }
        if (!out(output, "%s: %s = ", named->name, type_name(named->value.type))
                || !display_value(output, vm, &named->value, true, owner)
                || fputc('\n', output) == EOF) return false;

        if (depth != 0 && named->value.type == LEEL_VALUE_BLOCK
                && named->value.as.block != NULL
                && named->value.as.block != owner
                && leel_block_is_alive(named->value.as.block)) {
            const LeelBlock *nested = named->value.as.block;
            size_t nested_indent = indent + 2U;
            if (!out(output, "%*s", (int)nested_indent, "")
                    || fputs("nested fields:\n", output) == EOF
                    || !display_named_fields(output, vm, nested, nested_indent + 2U, depth - 1U)) {
                return false;
            }
        }
        shown++;
    }
    if (visible > shown) {
        size_t spaces;
        for (spaces = 0; spaces < indent; spaces++) {
            if (fputc(' ', output) == EOF) return false;
        }
        if (!out(output, "... %llu more fields\n", (unsigned long long)(visible - shown))) {
            return false;
        }
    }
    return true;
}

static bool display_block(FILE *output, const LeelVm *vm, const LeelBlock *block)
{
    size_t index;
    size_t count;
    if (block == NULL || !leel_block_is_alive(block)) return fputs("Block invalid\n", output) != EOF;
    if (!out(output, "Block#%llu\n", (unsigned long long)block->id)) return false;
    if (block->has_contract) {
        if (fputs("contract: ", output) == EOF
                || !display_contract(output, leel_block_contract(block))
                || fputc('\n', output) == EOF) return false;
    } else if (fputs("contract: none\n", output) == EOF) {
        return false;
    }
    if (fputs("fields:\n", output) == EOF
            || !display_named_fields(output, vm, block, 2U, 1U)) return false;
    if (fputs("body:\n", output) == EOF) return false;
    count = block->numeric_count < DISPLAY_LIMIT ? block->numeric_count : DISPLAY_LIMIT;
    for (index = 0; index < count; index++) {
        if (!out(output, "  [%llu] ", (unsigned long long)(index + 1))
                || !display_value(output, vm, &block->numeric[index], true, block)
                || fputc('\n', output) == EOF) return false;
    }
    return block->numeric_count <= count
        || out(output, "  ... %llu more body entries\n",
               (unsigned long long)(block->numeric_count - count));
}

bool leel_display_see(FILE *output, const LeelVm *vm, const LeelValue *value)
{
    if (output == NULL || vm == NULL || value == NULL) return false;
    if (value->type == LEEL_VALUE_BLOCK) return display_block(output, vm, value->as.block);
    if (value->type == LEEL_VALUE_CODE) {
        return display_value(output, vm, value, true, NULL) && fputc('\n', output) != EOF;
    }
    return false;
}
