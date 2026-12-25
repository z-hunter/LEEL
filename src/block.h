#ifndef LEEL_BLOCK_H
#define LEEL_BLOCK_H

#include "value.h"
#include "contract.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    LEEL_BLOCK_OK = 0,
    LEEL_BLOCK_INVALID_ARGUMENT,
    LEEL_BLOCK_DUPLICATE_NAME,
    LEEL_BLOCK_NOT_FOUND,
    LEEL_BLOCK_OUT_OF_RANGE,
    LEEL_BLOCK_OUT_OF_MEMORY,
    LEEL_BLOCK_INVALIDATED,
    LEEL_BLOCK_CROSS_OWNER,
    LEEL_BLOCK_OWNERSHIP_CYCLE,
    LEEL_BLOCK_TYPE_MISMATCH,
    LEEL_BLOCK_READ_ONLY
} LeelBlockStatus;

typedef enum {
    LEEL_BLOCK_SLOT_NAMED = 1,
    LEEL_BLOCK_SLOT_NUMERIC
} LeelBlockSlotKind;

typedef struct {
    /* Keep the two index spaces explicit; numeric indexes exposed to LEEL start at 1. */
    LeelBlockSlotKind kind;
    /* Zero-based stable index within the selected append-only vector. */
    size_t index;
    uint64_t owner_id;
} LeelBlockSlotRef;

typedef struct {
    char *name;
    LeelValue value;
    /* Historical versions stay addressable by stable Code slot indexes. */
    bool visible;
    size_t previous_visible;
} LeelNamedValue;

typedef struct {
    size_t named_count;
} LeelBlockCheckpoint;

typedef struct LeelBlock LeelBlock;

/* Internal control object: do not copy this struct; Block Values retain its address. */
struct LeelBlock {
    uint64_t id;
    uint64_t lexical_parent;
    LeelBlock *owner;
    LeelBlock **children;
    size_t child_count;
    size_t child_capacity;
    size_t references;
    bool alive;
    bool immortal;
    bool owner_pinned;
    bool invalidating;
    size_t invalidation_index;
    /* Numeric Code makes the body immutable; data-only numeric slots may change type-preservingly. */
    bool numeric_code_sealed;
    bool has_contract;
    LeelContract contract;
    /* Named values and numeric elements grow independently and are never removed in MVP. */
    LeelNamedValue *named;
    size_t named_count;
    size_t named_capacity;
    LeelValue *numeric;
    size_t numeric_count;
    size_t numeric_capacity;
};

/* A Root is an ordinary block initialized with lexical_parent == 0. */
LeelBlockStatus leel_block_init(LeelBlock *block, uint64_t lexical_parent);
/* Engine shutdown/build rollback hook; there is no corresponding LEEL delete operation. */
void leel_block_destroy(LeelBlock *block);
LeelBlockStatus leel_block_create_child(LeelBlock *owner, LeelValue *out);
LeelBlockStatus leel_block_move(LeelBlock *source, LeelBlock *target);
LeelBlockStatus leel_block_clone(const LeelBlock *prototype, LeelBlock *owner, LeelValue *out);
bool leel_block_retain(LeelBlock *block);
void leel_block_release(LeelBlock *block);
bool leel_block_is_alive(const LeelBlock *block);
LeelBlockStatus leel_block_resolve_id(LeelBlock *root, uint64_t id, LeelBlock **out);
LeelBlockStatus leel_block_define(LeelBlock *block, const char *name, const LeelValue *value);
/* Append a new current version while keeping prior slots alive for compiled references. */
LeelBlockStatus leel_block_publish(LeelBlock *block, const char *name, const LeelValue *value);
LeelBlockCheckpoint leel_block_checkpoint(const LeelBlock *block);
LeelBlockStatus leel_block_rollback(LeelBlock *block, LeelBlockCheckpoint checkpoint);
LeelBlockStatus leel_block_append(LeelBlock *block, const LeelValue *value);
LeelBlockStatus leel_block_find_name(const LeelBlock *block, const char *name, LeelBlockSlotRef *out);
LeelBlockStatus leel_block_find_numeric(const LeelBlock *block, size_t one_based_index,
                                        LeelBlockSlotRef *out);
LeelBlockStatus leel_block_read(const LeelBlock *block, LeelBlockSlotRef slot, LeelValue *out);
LeelBlockStatus leel_block_write(LeelBlock *block, LeelBlockSlotRef slot,
                                 const LeelValue *value);
/* Move an owned shape into a Block; the source is reset and Block teardown frees it. */
LeelBlockStatus leel_block_set_contract(LeelBlock *block, LeelContract *contract);
const LeelContract *leel_block_contract(const LeelBlock *block);

#endif
