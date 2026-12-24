#include "block.h"
#include "storage.h"

#include <stdlib.h>
#include <string.h>

static uint64_t next_block_id = 1;

static void unlink_child(LeelBlock *child)
{
    LeelBlock *owner = child->owner;
    size_t index;

    if (owner == NULL || !owner->alive) {
        child->owner = NULL;
        return;
    }
    for (index = 0; index < owner->child_count; index++) {
        if (owner->children[index] == child) {
            owner->child_count--;
            memmove(&owner->children[index], &owner->children[index + 1],
                    (owner->child_count - index) * sizeof(*owner->children));
            break;
        }
    }
    child->owner = NULL;
}

static void clear_payload(LeelBlock *block)
{
    size_t index;

    free(block->children);
    block->children = NULL;
    block->child_count = 0;
    block->child_capacity = 0;
    for (index = 0; index < block->named_count; index++) {
        free(block->named[index].name);
        leel_value_clear(&block->named[index].value);
    }
    for (index = 0; index < block->numeric_count; index++) {
        leel_value_clear(&block->numeric[index]);
    }
    free(block->named);
    block->named = NULL;
    block->named_count = 0;
    block->named_capacity = 0;
    free(block->numeric);
    block->numeric = NULL;
    block->numeric_count = 0;
    block->numeric_capacity = 0;
    leel_contract_clear(&block->contract);
    block->has_contract = false;
}

static void invalidate(LeelBlock *root)
{
    LeelBlock *block;

    if (root == NULL || !root->alive) {
        return;
    }
    root->alive = false;
    block = root;
    /* Destructive postorder avoids C recursion and invalidates children before releasing slots. */
    while (block != NULL) {
        if (block->child_count != 0) {
            LeelBlock *child = block->children[--block->child_count];
            child->alive = false;
            block = child;
        } else {
            LeelBlock *parent = block->owner;
            block->owner = NULL;
            clear_payload(block);
            block = parent;
        }
    }
}

LeelBlockStatus leel_block_init(LeelBlock *block, uint64_t lexical_parent)
{
    if (block == NULL) {
        return LEEL_BLOCK_INVALID_ARGUMENT;
    }
    if (next_block_id == 0) {
        return LEEL_BLOCK_OUT_OF_MEMORY;
    }
    *block = (LeelBlock){0};
    block->id = next_block_id++;
    block->lexical_parent = lexical_parent;
    block->alive = true;
    block->immortal = lexical_parent == 0;
    return LEEL_BLOCK_OK;
}

void leel_block_destroy(LeelBlock *block)
{
    if (block == NULL || !block->alive) {
        return;
    }
    unlink_child(block);
    invalidate(block);
    if (!block->immortal && block->references == 0) {
        free(block);
    }
}

LeelBlockStatus leel_block_create_child(LeelBlock *owner, LeelValue *out)
{
    LeelBlock *child;
    void *grown;
    size_t capacity;

    if (owner == NULL || out == NULL || out->type != LEEL_VALUE_NONE) {
        return LEEL_BLOCK_INVALID_ARGUMENT;
    }
    if (!owner->alive) {
        return LEEL_BLOCK_INVALIDATED;
    }
    if (owner->child_count == SIZE_MAX
            || !leel_storage_reserve(owner->children, owner->child_capacity,
                                     owner->child_count + 1, sizeof(*owner->children),
                                     &grown, &capacity)) {
        return LEEL_BLOCK_OUT_OF_MEMORY;
    }
    owner->children = (LeelBlock **)grown;
    owner->child_capacity = capacity;
    child = (LeelBlock *)calloc(1, sizeof(*child));
    if (child == NULL) {
        return LEEL_BLOCK_OUT_OF_MEMORY;
    }
    if (leel_block_init(child, owner->id) != LEEL_BLOCK_OK) {
        free(child);
        return LEEL_BLOCK_OUT_OF_MEMORY;
    }
    child->owner = owner;
    child->references = 1;
    owner->children[owner->child_count++] = child;
    out->type = LEEL_VALUE_BLOCK;
    out->as.block = child;
    return LEEL_BLOCK_OK;
}

bool leel_block_retain(LeelBlock *block)
{
    if (block == NULL || block->references == SIZE_MAX) {
        return false;
    }
    block->references++;
    return true;
}

void leel_block_release(LeelBlock *block)
{
    if (block == NULL || block->references == 0) {
        return;
    }
    block->references--;
    if (!block->immortal && block->references == 0) {
        if (block->alive) {
            unlink_child(block);
            invalidate(block);
        }
        free(block);
    }
}

bool leel_block_is_alive(const LeelBlock *block)
{
    return block != NULL && block->alive;
}

LeelBlockStatus leel_block_resolve_id(LeelBlock *root, uint64_t id, LeelBlock **out)
{
    LeelBlock *current;

    if (root == NULL || out == NULL || id == 0) {
        return LEEL_BLOCK_INVALID_ARGUMENT;
    }
    *out = NULL;
    if (!root->alive) {
        return LEEL_BLOCK_INVALIDATED;
    }
    /* Walk child/owner links in depth-first order without recursion or allocation. */
    for (current = root; current != NULL;) {
        if (current->id == id) {
            *out = current;
            return LEEL_BLOCK_OK;
        }
        if (current->child_count != 0) {
            current = current->children[0];
            continue;
        }
        while (current != root) {
            LeelBlock *parent = current->owner;
            size_t index;
            if (parent == NULL) {
                return LEEL_BLOCK_INVALIDATED;
            }
            for (index = 0; index < parent->child_count; index++) {
                if (parent->children[index] == current) {
                    break;
                }
            }
            if (index == parent->child_count) {
                return LEEL_BLOCK_INVALIDATED;
            }
            if (index + 1 < parent->child_count) {
                current = parent->children[index + 1];
                break;
            }
            current = parent;
        }
        if (current == root) {
            return LEEL_BLOCK_NOT_FOUND;
        }
    }
    return LEEL_BLOCK_NOT_FOUND;
}

static LeelBlockStatus validate_owner(const LeelBlock *block, const LeelValue *value)
{
    LeelBlock *target;
    const LeelBlock *ancestor;

    if (value->type != LEEL_VALUE_BLOCK) {
        return LEEL_BLOCK_OK;
    }
    target = value->as.block;
    if (target == NULL || !target->alive) {
        return LEEL_BLOCK_INVALIDATED;
    }
    for (ancestor = block; ancestor != NULL; ancestor = ancestor->owner) {
        if (ancestor == target) {
            return LEEL_BLOCK_OWNERSHIP_CYCLE;
        }
    }
    return target->owner == block ? LEEL_BLOCK_OK : LEEL_BLOCK_CROSS_OWNER;
}

LeelBlockStatus leel_block_define(LeelBlock *block, const char *name, const LeelValue *value)
{
    size_t length;
    char *copy;
    LeelValue retained = LEEL_VALUE_INIT;
    LeelBlockSlotRef existing;
    LeelBlockStatus status;
    void *grown;
    size_t capacity;

    if (block == NULL || name == NULL || value == NULL || value->type == LEEL_VALUE_NONE) {
        return LEEL_BLOCK_INVALID_ARGUMENT;
    }
    if (!block->alive) {
        return LEEL_BLOCK_INVALIDATED;
    }
    status = validate_owner(block, value);
    if (status != LEEL_BLOCK_OK) {
        return status;
    }
    if (leel_block_find_name(block, name, &existing) == LEEL_BLOCK_OK) {
        return LEEL_BLOCK_DUPLICATE_NAME;
    }
    length = strlen(name);
    if (length == SIZE_MAX) {
        return LEEL_BLOCK_OUT_OF_MEMORY;
    }
    copy = (char *)malloc(length + 1);
    if (copy == NULL) {
        return LEEL_BLOCK_OUT_OF_MEMORY;
    }
    if (!leel_value_copy_for_slot(value, &retained)) {
        free(copy);
        return LEEL_BLOCK_OUT_OF_MEMORY;
    }
    if (block->named_count == SIZE_MAX
            || !leel_storage_reserve(block->named, block->named_capacity,
                                     block->named_count + 1, sizeof(*block->named),
                                     &grown, &capacity)) {
        free(copy);
        leel_value_clear(&retained);
        return LEEL_BLOCK_OUT_OF_MEMORY;
    }
    block->named = (LeelNamedValue *)grown;
    block->named_capacity = capacity;
    /* Publish name and value together after all fallible work has succeeded. */
    memcpy(copy, name, length + 1);
    block->named[block->named_count].name = copy;
    block->named[block->named_count].value = retained;
    block->named_count++;
    return LEEL_BLOCK_OK;
}

LeelBlockStatus leel_block_append(LeelBlock *block, const LeelValue *value)
{
    LeelValue retained = LEEL_VALUE_INIT;
    LeelBlockStatus status;
    void *grown;
    size_t capacity;

    if (block == NULL || value == NULL || value->type == LEEL_VALUE_NONE) {
        return LEEL_BLOCK_INVALID_ARGUMENT;
    }
    if (!block->alive) {
        return LEEL_BLOCK_INVALIDATED;
    }
    status = validate_owner(block, value);
    if (status != LEEL_BLOCK_OK) {
        return status;
    }
    if (block->numeric_count == SIZE_MAX || !leel_value_copy_for_slot(value, &retained)) {
        return LEEL_BLOCK_OUT_OF_MEMORY;
    }
    if (!leel_storage_reserve(block->numeric, block->numeric_capacity,
                              block->numeric_count + 1, sizeof(*block->numeric),
                              &grown, &capacity)) {
        leel_value_clear(&retained);
        return LEEL_BLOCK_OUT_OF_MEMORY;
    }
    block->numeric = (LeelValue *)grown;
    block->numeric_capacity = capacity;
    block->numeric[block->numeric_count++] = retained;
    if (value->type == LEEL_VALUE_CODE) {
        block->numeric_code_sealed = true;
    }
    return LEEL_BLOCK_OK;
}

LeelBlockStatus leel_block_find_name(const LeelBlock *block, const char *name, LeelBlockSlotRef *out)
{
    size_t index;

    if (block == NULL || name == NULL || out == NULL) {
        return LEEL_BLOCK_INVALID_ARGUMENT;
    }
    if (!block->alive) {
        return LEEL_BLOCK_INVALIDATED;
    }
    for (index = 0; index < block->named_count; index++) {
        if (strcmp(block->named[index].name, name) == 0) {
            out->kind = LEEL_BLOCK_SLOT_NAMED;
            out->index = index;
            out->owner_id = block->id;
            return LEEL_BLOCK_OK;
        }
    }
    return LEEL_BLOCK_NOT_FOUND;
}

LeelBlockStatus leel_block_find_numeric(const LeelBlock *block, size_t one_based_index,
                                        LeelBlockSlotRef *out)
{
    if (block == NULL || out == NULL) {
        return LEEL_BLOCK_INVALID_ARGUMENT;
    }
    if (!block->alive) {
        return LEEL_BLOCK_INVALIDATED;
    }
    if (one_based_index == 0 || one_based_index > block->numeric_count) {
        return LEEL_BLOCK_OUT_OF_RANGE;
    }
    out->kind = LEEL_BLOCK_SLOT_NUMERIC;
    out->index = one_based_index - 1;
    out->owner_id = block->id;
    return LEEL_BLOCK_OK;
}

LeelBlockStatus leel_block_read(const LeelBlock *block, LeelBlockSlotRef slot, LeelValue *out)
{
    const LeelValue *value;

    if (block == NULL || out == NULL || out->type != LEEL_VALUE_NONE) {
        return LEEL_BLOCK_INVALID_ARGUMENT;
    }
    if (!block->alive) {
        return LEEL_BLOCK_INVALIDATED;
    }
    if (slot.owner_id != block->id) {
        return LEEL_BLOCK_INVALID_ARGUMENT;
    }
    if (slot.kind == LEEL_BLOCK_SLOT_NAMED) {
        if (slot.index >= block->named_count) {
            return LEEL_BLOCK_OUT_OF_RANGE;
        }
        value = &block->named[slot.index].value;
    } else if (slot.kind == LEEL_BLOCK_SLOT_NUMERIC) {
        if (slot.index >= block->numeric_count) {
            return LEEL_BLOCK_OUT_OF_RANGE;
        }
        value = &block->numeric[slot.index];
    } else {
        return LEEL_BLOCK_INVALID_ARGUMENT;
    }
    return leel_value_copy(value, out) ? LEEL_BLOCK_OK : LEEL_BLOCK_OUT_OF_MEMORY;
}

LeelBlockStatus leel_block_write(LeelBlock *block, LeelBlockSlotRef slot,
                                 const LeelValue *value)
{
    LeelValue *destination;
    LeelValue replacement = LEEL_VALUE_INIT;

    if (block == NULL || value == NULL || value->type == LEEL_VALUE_NONE) {
        return LEEL_BLOCK_INVALID_ARGUMENT;
    }
    if (!block->alive) {
        return LEEL_BLOCK_INVALIDATED;
    }
    if (slot.owner_id != block->id) {
        return LEEL_BLOCK_INVALID_ARGUMENT;
    }
    if (slot.kind == LEEL_BLOCK_SLOT_NAMED) {
        if (slot.index >= block->named_count) {
            return LEEL_BLOCK_OUT_OF_RANGE;
        }
        destination = &block->named[slot.index].value;
    } else if (slot.kind == LEEL_BLOCK_SLOT_NUMERIC) {
        if (slot.index >= block->numeric_count) {
            return LEEL_BLOCK_OUT_OF_RANGE;
        }
        if (block->numeric_code_sealed) {
            return LEEL_BLOCK_READ_ONLY;
        }
        destination = &block->numeric[slot.index];
    } else {
        return LEEL_BLOCK_INVALID_ARGUMENT;
    }
    if ((destination->type != LEEL_VALUE_INT && destination->type != LEEL_VALUE_STRING)
            || value->type != destination->type) {
        return LEEL_BLOCK_TYPE_MISMATCH;
    }
    if (!leel_value_copy_for_slot(value, &replacement)) {
        return LEEL_BLOCK_OUT_OF_MEMORY;
    }
    /* Retain first so a string can safely be assigned from the same slot. */
    leel_value_clear(destination);
    *destination = replacement;
    return LEEL_BLOCK_OK;
}

LeelBlockStatus leel_block_set_contract(LeelBlock *block, LeelContract *contract)
{
    if (block == NULL || contract == NULL || !block->alive || block->has_contract) {
        return LEEL_BLOCK_INVALID_ARGUMENT;
    }
    block->contract = *contract;
    *contract = (LeelContract)LEEL_CONTRACT_INIT;
    block->has_contract = true;
    block->numeric_code_sealed = true;
    return LEEL_BLOCK_OK;
}

const LeelContract *leel_block_contract(const LeelBlock *block)
{
    return block != NULL && block->alive && block->has_contract ? &block->contract : NULL;
}
