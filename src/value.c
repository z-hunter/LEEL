#include "value.h"
#include "block.h"

#include <stdlib.h>
#include <string.h>

struct LeelString {
    size_t references;
    size_t length;
};

struct LeelBlockLease {
    size_t references;
    size_t count;
    LeelBlock *alignment;
};

static LeelBlock **lease_owners(struct LeelBlockLease *lease)
{
    return (LeelBlock **)(lease + 1);
}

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

bool leel_value_local_field_code(size_t input_index, uint8_t slot_kind,
                                 size_t slot_index, const void *key,
                                 size_t key_length, LeelValue *out)
{
    LeelValue name = LEEL_VALUE_INIT;
    if (out == NULL || out->type != LEEL_VALUE_NONE
            || (slot_kind != LEEL_BLOCK_SLOT_NAMED
                && slot_kind != LEEL_BLOCK_SLOT_NUMERIC)
            || (slot_kind == LEEL_BLOCK_SLOT_NAMED
                && !leel_value_string(key, key_length, &name))) return false;
    out->type = LEEL_VALUE_CODE;
    out->as.code.operand = (uint64_t)input_index;
    out->as.code.slot_kind = slot_kind;
    if (slot_kind == LEEL_BLOCK_SLOT_NAMED) out->as.code.key = name.as.string;
    else out->as.code.slot_index = slot_index;
    out->as.code.opcode = LEEL_CODE_READ_LOCAL_FIELD;
    return true;
}

LeelValue leel_value_execute_code(void)
{
    LeelValue result = LEEL_VALUE_INIT;
    result.type = LEEL_VALUE_CODE;
    result.as.code.opcode = LEEL_CODE_EXECUTE;
    return result;
}

LeelValue leel_value_self_code(void)
{
    LeelValue result = LEEL_VALUE_INIT;
    result.type = LEEL_VALUE_CODE;
    result.as.code.opcode = LEEL_CODE_READ_SELF;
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
    } else if (source->type == LEEL_VALUE_BLOCK) {
        if (!leel_block_retain(source->as.block)) return false;
        if (source->lease != NULL) {
            if (source->lease->references == SIZE_MAX) {
                leel_block_release(source->as.block);
                return false;
            }
            source->lease->references++;
        }
    } else if (source->type == LEEL_VALUE_CODE
            && source->as.code.opcode == LEEL_CODE_READ_LOCAL_FIELD
            && source->as.code.slot_kind == LEEL_BLOCK_SLOT_NAMED
            && source->as.code.key != NULL) {
        if (source->as.code.key->references == SIZE_MAX) return false;
        source->as.code.key->references++;
    }
    *out = *source;
    return true;
}

static void release_lease(struct LeelBlockLease *lease)
{
    size_t index;
    if (lease == NULL || --lease->references != 0) return;
    for (index = 0; index < lease->count; index++) leel_block_release(lease_owners(lease)[index]);
    free(lease);
}

bool leel_value_copy_for_stack(const LeelValue *source, LeelValue *out)
{
    LeelBlock *owner;
    struct LeelBlockLease *lease;
    size_t count = 0;
    size_t index = 0;
    size_t bytes;

    if (!leel_value_copy(source, out)) return false;
    if (out->type != LEEL_VALUE_BLOCK || out->lease != NULL || out->as.block == NULL) return true;
    for (owner = out->as.block->owner; owner != NULL && !owner->immortal; owner = owner->owner) {
        if (count == SIZE_MAX) goto fail;
        count++;
    }
    if (count == 0) return true;
    if (count > (SIZE_MAX - sizeof(*lease)) / sizeof(LeelBlock *)) goto fail;
    bytes = sizeof(*lease) + count * sizeof(LeelBlock *);
    lease = (struct LeelBlockLease *)malloc(bytes);
    if (lease == NULL) goto fail;
    lease->references = 1;
    lease->count = 0;
    for (owner = out->as.block->owner; owner != NULL && !owner->immortal; owner = owner->owner) {
        if (!leel_block_retain(owner)) {
            release_lease(lease);
            goto fail;
        }
        lease_owners(lease)[index++] = owner;
        lease->count = index;
    }
    out->lease = lease;
    return true;

fail:
    leel_value_clear(out);
    return false;
}

bool leel_value_copy_for_slot(const LeelValue *source, LeelValue *out)
{
    if (!leel_value_copy(source, out)) return false;
    if (out->lease != NULL) {
        release_lease(out->lease);
        out->lease = NULL;
    }
    return true;
}

void leel_value_clear(LeelValue *value)
{
    if (value == NULL) {
        return;
    }
    if (value->type == LEEL_VALUE_STRING && value->as.string != NULL) {
        value->as.string->references--;
        if (value->as.string->references == 0) free(value->as.string);
    } else if (value->type == LEEL_VALUE_CODE
            && value->as.code.opcode == LEEL_CODE_READ_LOCAL_FIELD
            && value->as.code.slot_kind == LEEL_BLOCK_SLOT_NAMED
            && value->as.code.key != NULL) {
        value->as.code.key->references--;
        if (value->as.code.key->references == 0) free(value->as.code.key);
    } else if (value->type == LEEL_VALUE_BLOCK && value->as.block != NULL) {
        leel_block_release(value->as.block);
    }
    release_lease(value->lease);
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
