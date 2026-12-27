#ifndef LEEL_VALUE_H
#define LEEL_VALUE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    LEEL_VALUE_NONE = 0,
    LEEL_VALUE_INT,
    LEEL_VALUE_STRING,
    LEEL_VALUE_BLOCK,
    LEEL_VALUE_CODE
} LeelValueType;

typedef struct LeelString LeelString;
struct LeelBlock;
struct LeelBlockLease;

typedef enum {
    LEEL_CODE_NONE = 0,
    LEEL_CODE_PRIMITIVE,
    LEEL_CODE_READ_SLOT,
    LEEL_CODE_REF_SLOT,
    LEEL_CODE_WRITE_SLOT,
    LEEL_CODE_REF_PRIMITIVE,
    LEEL_CODE_READ_LOCAL,
    LEEL_CODE_READ_LOCAL_FIELD,
    LEEL_CODE_CALL_SLOT,
    LEEL_CODE_CALL_METHOD,
    LEEL_CODE_CALL_STANDARD_METHOD,
    LEEL_CODE_CALL_IMPLICIT_METHOD,
    LEEL_CODE_READ_SELF,
    LEEL_CODE_READ_SELF_SLOT,
    LEEL_CODE_WRITE_SELF_SLOT,
    LEEL_CODE_EXECUTE
} LeelCodeOp;

typedef struct {
    uint64_t operand;
    /* A dynamic named-field Code owns key; other operations use slot_index. */
    union {
        size_t slot_index;
        LeelString *key;
    };
    LeelCodeOp opcode;
    uint8_t slot_kind;
} LeelCode;

typedef struct {
    LeelValueType type;
    union {
        int64_t integer;
        LeelString *string;
        struct LeelBlock *block;
        LeelCode code;
    } as;
    /* Stack-held Block aliases share a lease on their non-Root owner chain. */
    struct LeelBlockLease *lease;
} LeelValue;

#define LEEL_VALUE_INIT { LEEL_VALUE_NONE, { 0 }, NULL }

LeelValue leel_value_int(int64_t value);
LeelValue leel_value_primitive_code(size_t primitive_index);
LeelValue leel_value_primitive_reference_code(size_t primitive_index);
LeelValue leel_value_local_code(size_t input_index);
bool leel_value_local_field_code(size_t input_index, uint8_t slot_kind,
                                 size_t slot_index, const void *key,
                                 size_t key_length, LeelValue *out);
LeelValue leel_value_execute_code(void);
LeelValue leel_value_self_code(void);
LeelValue leel_value_slot_code(uint64_t owner_id, uint8_t slot_kind, size_t slot_index);
LeelValue leel_value_slot_operation_code(LeelCodeOp opcode, uint64_t owner_id,
                                         uint8_t slot_kind, size_t slot_index);
bool leel_value_string(const void *bytes, size_t length, LeelValue *out);
/* Copy retains strings and Block controls; clear releases them and resets to NONE. */
bool leel_value_copy(const LeelValue *source, LeelValue *out);
bool leel_value_copy_for_stack(const LeelValue *source, LeelValue *out);
bool leel_value_copy_for_slot(const LeelValue *source, LeelValue *out);
void leel_value_clear(LeelValue *value);
const unsigned char *leel_value_string_bytes(const LeelValue *value);
size_t leel_value_string_length(const LeelValue *value);

#endif
