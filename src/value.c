#include "value.h"
#include "block.h"

#include <stdlib.h>
#include <string.h>

struct LeelString {
    size_t references;
    size_t length;
};

static unsigned char *string_bytes(LeelString *string)
{
    return (unsigned char *)(string + 1);
}

LeelValue leel_value_int(int64_t value)
{
    LeelValue result = LEEL_VALUE_INIT;
    result.type = LEEL_VALUE_INT;
    result.as.integer = value;
    return result;
}

LeelValue leel_value_primitive_code(size_t primitive_index)
{
    LeelValue result = LEEL_VALUE_INIT;
    result.type = LEEL_VALUE_CODE;
    result.as.code.operand = (uint64_t)primitive_index;
    result.as.code.opcode = LEEL_CODE_PRIMITIVE;
    return result;
}

LeelValue leel_value_primitive_reference_code(size_t primitive_index)
{
    LeelValue result = LEEL_VALUE_INIT;
    result.type = LEEL_VALUE_CODE;
    result.as.code.operand = (uint64_t)primitive_index;
    result.as.code.opcode = LEEL_CODE_REF_PRIMITIVE;
    return result;
}

LeelValue leel_value_local_code(size_t input_index)
{
    LeelValue result = LEEL_VALUE_INIT;
    result.type = LEEL_VALUE_CODE;
    result.as.code.operand = (uint64_t)input_index;
    result.as.code.opcode = LEEL_CODE_READ_LOCAL;
    return result;
}

LeelValue leel_value_execute_code(void)
{
    LeelValue result = LEEL_VALUE_INIT;
    result.type = LEEL_VALUE_CODE;
    result.as.code.opcode = LEEL_CODE_EXECUTE;
    return result;
}

LeelValue leel_value_slot_code(uint64_t owner_id, uint8_t slot_kind, size_t slot_index)
{
    return leel_value_slot_operation_code(LEEL_CODE_READ_SLOT, owner_id, slot_kind, slot_index);
}

LeelValue leel_value_slot_operation_code(LeelCodeOp opcode, uint64_t owner_id,
                                         uint8_t slot_kind, size_t slot_index)
{
    LeelValue result = LEEL_VALUE_INIT;
    result.type = LEEL_VALUE_CODE;
    result.as.code.operand = owner_id;
    result.as.code.slot_kind = slot_kind;
    result.as.code.slot_index = slot_index;
    result.as.code.opcode = opcode;
    return result;
}

bool leel_value_string(const void *bytes, size_t length, LeelValue *out)
{
    LeelString *string;

    if (out == NULL || out->type != LEEL_VALUE_NONE || (bytes == NULL && length != 0)) {
        return false;
    }
    if (length > SIZE_MAX - sizeof(*string) - 1) {
        return false;
    }
    string = (LeelString *)malloc(sizeof(*string) + length + 1);
    if (string == NULL) {
        return false;
    }
    string->references = 1;
    string->length = length;
    if (length != 0) {
        memcpy(string_bytes(string), bytes, length);
    }
    string_bytes(string)[length] = 0;
    out->type = LEEL_VALUE_STRING;
    out->as.string = string;
    return true;
}

bool leel_value_copy(const LeelValue *source, LeelValue *out)
{
    if (source == NULL || out == NULL || out->type != LEEL_VALUE_NONE || source->type == LEEL_VALUE_NONE) {
        return false;
    }
    if (source->type == LEEL_VALUE_STRING) {
        if (source->as.string == NULL || source->as.string->references == SIZE_MAX) {
            return false;
        }
        source->as.string->references++;
    } else if (source->type == LEEL_VALUE_BLOCK && !leel_block_retain(source->as.block)) {
        return false;
    }
    *out = *source;
    return true;
}

void leel_value_clear(LeelValue *value)
{
    if (value == NULL) {
        return;
    }
    if (value->type == LEEL_VALUE_STRING && value->as.string != NULL) {
        value->as.string->references--;
        if (value->as.string->references == 0) {
            free(value->as.string);
        }
    } else if (value->type == LEEL_VALUE_BLOCK && value->as.block != NULL) {
        leel_block_release(value->as.block);
    }
    *value = (LeelValue)LEEL_VALUE_INIT;
}

const unsigned char *leel_value_string_bytes(const LeelValue *value)
{
    return value != NULL && value->type == LEEL_VALUE_STRING && value->as.string != NULL
        ? (const unsigned char *)(value->as.string + 1) : NULL;
}

size_t leel_value_string_length(const LeelValue *value)
{
    return value != NULL && value->type == LEEL_VALUE_STRING && value->as.string != NULL
        ? value->as.string->length : 0;
}
