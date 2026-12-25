#include "block.h"
#include "storage.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    const LeelBlock *source;
    LeelBlock *copy;
} BlockCopy;

static int compare_block_ids(const void *left, const void *right)
{
    const BlockCopy *a = (const BlockCopy *)left;
    const BlockCopy *b = (const BlockCopy *)right;
    return a->source->id < b->source->id ? -1 : a->source->id > b->source->id;
}

static LeelBlock *find_block_copy(const BlockCopy *copies, size_t count, uint64_t id)
{
    size_t low = 0;
    size_t high = count;
    while (low < high) {
        size_t middle = low + (high - low) / 2;
        if (copies[middle].source->id == id) return copies[middle].copy;
        if (copies[middle].source->id < id) low = middle + 1;
        else high = middle;
    }
    return NULL;
}

static bool copy_contract(const LeelContract *source, LeelContract *out)
{
    size_t index;
    LeelContract copy = LEEL_CONTRACT_INIT;
    if ((source->input_count != 0 && source->inputs == NULL)
            || (source->output_count != 0 && source->outputs == NULL)) return false;
    if (source->input_count != 0) {
        if (source->input_count > SIZE_MAX / sizeof(*copy.inputs)) return false;
        copy.inputs = (LeelContractInput *)calloc(source->input_count, sizeof(*copy.inputs));
        if (copy.inputs == NULL) return false;
        copy.input_count = copy.input_capacity = source->input_count;
        for (index = 0; index < source->input_count; index++) {
            copy.inputs[index].type = source->inputs[index].type;
            if (source->inputs[index].name != NULL) {
                size_t length = strlen(source->inputs[index].name);
                copy.inputs[index].name = (char *)malloc(length + 1);
                if (copy.inputs[index].name == NULL) goto fail;
                memcpy(copy.inputs[index].name, source->inputs[index].name, length + 1);
            }
        }
    }
    if (source->output_count != 0) {
        if (source->output_count > SIZE_MAX / sizeof(*copy.outputs)) goto fail;
        copy.outputs = (LeelValueType *)malloc(source->output_count * sizeof(*copy.outputs));
        if (copy.outputs == NULL) goto fail;
        memcpy(copy.outputs, source->outputs, source->output_count * sizeof(*copy.outputs));
        copy.output_count = copy.output_capacity = source->output_count;
    }
    *out = copy;
    return true;

fail:
    leel_contract_clear(&copy);
    return false;
}

static LeelBlockStatus copy_value_remapped(const LeelValue *source, const BlockCopy *copies,
                                           size_t count, LeelValue *out)
{
    LeelValue value = *source;
    if (source->type == LEEL_VALUE_BLOCK) {
        if (source->as.block == NULL || !source->as.block->alive) {
            return LEEL_BLOCK_INVALIDATED;
        }
        LeelBlock *mapped = find_block_copy(copies, count, source->as.block->id);
        if (mapped != NULL) value.as.block = mapped;
    } else if (source->type == LEEL_VALUE_CODE
            && (source->as.code.opcode == LEEL_CODE_READ_SLOT
                || source->as.code.opcode == LEEL_CODE_REF_SLOT
                || source->as.code.opcode == LEEL_CODE_WRITE_SLOT
                || source->as.code.opcode == LEEL_CODE_CALL_SLOT
                || source->as.code.opcode == LEEL_CODE_CALL_METHOD
                || source->as.code.opcode == LEEL_CODE_CALL_STANDARD_METHOD
                || source->as.code.opcode == LEEL_CODE_CALL_IMPLICIT_METHOD
                || source->as.code.opcode == LEEL_CODE_READ_SELF_SLOT
                || source->as.code.opcode == LEEL_CODE_WRITE_SELF_SLOT)) {
        /* These operations encode their lexical Block owner in operand. */
        LeelBlock *mapped = find_block_copy(copies, count, source->as.code.operand);
        if (mapped != NULL) value.as.code.operand = mapped->id;
    }
    return leel_value_copy_for_slot(&value, out) ? LEEL_BLOCK_OK : LEEL_BLOCK_OUT_OF_MEMORY;
}

LeelBlockStatus leel_block_clone(const LeelBlock *prototype, LeelBlock *owner, LeelValue *out)
{
    BlockCopy *copies = NULL;
    size_t count = 0;
    size_t capacity = 0;
    size_t index;
    void *grown;
    LeelBlockStatus status;
    LeelBlockStatus failure = LEEL_BLOCK_OUT_OF_MEMORY;

    if (prototype == NULL || owner == NULL || out == NULL || out->type != LEEL_VALUE_NONE
            || !prototype->alive || !owner->alive) return LEEL_BLOCK_INVALID_ARGUMENT;
    {
        const LeelBlock *ancestor;
        for (ancestor = owner; ancestor != NULL; ancestor = ancestor->owner) {
            if (ancestor == prototype) return LEEL_BLOCK_OWNERSHIP_CYCLE;
        }
    }
    status = leel_block_create_child(owner, out);
    if (status != LEEL_BLOCK_OK) return status;
    if (!leel_storage_reserve(copies, capacity, 1, sizeof(*copies), &grown, &capacity)) goto fail;
    copies = (BlockCopy *)grown;
    copies[count++] = (BlockCopy){ prototype, out->as.block };
    for (index = 0; index < count; index++) {
        const LeelBlock *source = copies[index].source;
        LeelBlock *copy = copies[index].copy;
        size_t child_index;
        for (child_index = 0; child_index < source->child_count; child_index++) {
            LeelValue child = LEEL_VALUE_INIT;
            if (count == SIZE_MAX
                    || !leel_storage_reserve(copies, capacity, count + 1,
                                             sizeof(*copies), &grown, &capacity)) goto fail;
            copies = (BlockCopy *)grown;
            status = leel_block_create_child(copy, &child);
            if (status != LEEL_BLOCK_OK) goto fail;
            child.as.block->owner_pinned = true;
            copies[count++] = (BlockCopy){ source->children[child_index], child.as.block };
            leel_value_clear(&child);
        }
    }
    qsort(copies, count, sizeof(*copies), compare_block_ids);
    for (index = 0; index < count; index++) {
        const LeelBlock *source = copies[index].source;
        LeelBlock *copy = copies[index].copy;
        size_t item;
        copy->numeric_code_sealed = source->numeric_code_sealed;
        if (source->has_contract) {
            if (!copy_contract(&source->contract, &copy->contract)) goto fail;
            copy->has_contract = true;
        }
        for (item = 0; item < source->named_count; item++) {
            const LeelNamedValue *named = &source->named[item];
            size_t length = strlen(named->name);
            char *name = (char *)malloc(length + 1);
            LeelValue value = LEEL_VALUE_INIT;
            size_t slot_capacity;
            void *slot_grown;
            if (name == NULL) goto fail;
            memcpy(name, named->name, length + 1);
            status = copy_value_remapped(&named->value, copies, count, &value);
            if (status != LEEL_BLOCK_OK) {
                free(name);
                failure = status;
                goto fail;
            }
            if (copy->named_count == SIZE_MAX
                    || !leel_storage_reserve(copy->named, copy->named_capacity,
                                             copy->named_count + 1, sizeof(*copy->named),
                                             &slot_grown, &slot_capacity)) {
                free(name);
                leel_value_clear(&value);
                goto fail;
            }
            copy->named = (LeelNamedValue *)slot_grown;
            copy->named_capacity = slot_capacity;
            copy->named[copy->named_count++] = (LeelNamedValue){
                name, value, named->visible, named->previous_visible
            };
        }
        for (item = 0; item < source->numeric_count; item++) {
            LeelValue value = LEEL_VALUE_INIT;
            status = copy_value_remapped(&source->numeric[item], copies, count, &value);
            if (status != LEEL_BLOCK_OK) {
                failure = status;
                goto fail;
            }
            status = leel_block_append(copy, &value);
            leel_value_clear(&value);
            if (status != LEEL_BLOCK_OK) goto fail;
        }
    }
    free(copies);
    return LEEL_BLOCK_OK;

fail:
    free(copies);
    leel_value_clear(out);
    return failure;
}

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
    LeelBlock *parent;
    bool descended;

    if (root == NULL || !root->alive) {
        return;
    }
    root->alive = false;
    root->invalidating = true;
    /* Mark every descendant before releasing any slot, so weak back-references cannot
       recursively invalidate or free a node that this walk has yet to visit. */
    block = root;
    while (block != NULL) {
        descended = false;
        if (block->invalidation_index < block->child_count) {
            LeelBlock *child = block->children[block->invalidation_index++];
            child->alive = false;
            child->invalidating = true;
            descended = true;
            block = child;
        }
        if (descended) continue;
        parent = block->owner;
        if (block == root) break;
        block = parent;
    }
    block = root;
    /* Destructive postorder avoids C recursion and invalidates children before releasing slots. */
    while (block != NULL) {
        if (block->child_count != 0) {
            LeelBlock *child = block->children[--block->child_count];
            child->alive = false;
            block = child;
        } else {
            LeelBlock *owner = block->owner;
            block->owner = NULL;
            block->owner_pinned = false;
            clear_payload(block);
            block->invalidating = false;
            block->invalidation_index = 0;
            if (block != root && !block->immortal && block->references == 0) free(block);
            block = owner;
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
    block->owner_pinned = false;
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
    if (!block->immortal && block->references == 0 && !block->owner_pinned
            && !block->invalidating) {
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

    if (value->type != LEEL_VALUE_BLOCK) {
        return LEEL_BLOCK_OK;
    }
    target = value->as.block;
    if (target == NULL || !target->alive) {
        return LEEL_BLOCK_INVALIDATED;
    }
    return target == block ? LEEL_BLOCK_OWNERSHIP_CYCLE : LEEL_BLOCK_OK;
}

LeelBlockStatus leel_block_move(LeelBlock *source, LeelBlock *target)
{
    LeelBlock *old_owner;
    LeelBlockSlotRef source_slot = {0};
    LeelValue source_value = LEEL_VALUE_INIT;
    void *grown;
    size_t capacity;
    size_t index;
    size_t name_matches = 0;
    bool has_name = false;
    LeelBlockStatus status;

    if (source == NULL || target == NULL || source == target || !source->alive || !target->alive) {
        return LEEL_BLOCK_INVALID_ARGUMENT;
    }
    if (source->immortal) return LEEL_BLOCK_READ_ONLY;
    for (old_owner = target; old_owner != NULL; old_owner = old_owner->owner) {
        if (old_owner == source) return LEEL_BLOCK_OWNERSHIP_CYCLE;
    }
    old_owner = source->owner;
    if (old_owner == NULL) return LEEL_BLOCK_INVALID_ARGUMENT;
    for (index = 0; index < old_owner->named_count; index++) {
        if (old_owner->named[index].visible
                && old_owner->named[index].value.type == LEEL_VALUE_BLOCK
                && old_owner->named[index].value.as.block == source) {
            source_slot = (LeelBlockSlotRef){ LEEL_BLOCK_SLOT_NAMED, index, old_owner->id };
            name_matches++;
        }
    }
    if (name_matches > 1) return LEEL_BLOCK_DUPLICATE_NAME;
    has_name = name_matches == 1;
    if (target == old_owner) {
        if (!has_name) source->owner_pinned = true;
        return LEEL_BLOCK_OK;
    }
    if (target->child_count == SIZE_MAX
            || !leel_storage_reserve(target->children, target->child_capacity,
                                     target->child_count + 1, sizeof(*target->children),
                                     &grown, &capacity)) {
        return LEEL_BLOCK_OUT_OF_MEMORY;
    }
    target->children = (LeelBlock **)grown;
    target->child_capacity = capacity;
    if (has_name) {
        LeelBlockSlotRef collision;
        const char *name = old_owner->named[source_slot.index].name;
        if (leel_block_find_name(target, name, &collision) == LEEL_BLOCK_OK) {
            return LEEL_BLOCK_DUPLICATE_NAME;
        }
        source_value = old_owner->named[source_slot.index].value;
        status = leel_block_publish(target, name, &source_value);
        if (status != LEEL_BLOCK_OK) return status;
    }
    unlink_child(source);
    source->owner = target;
    target->children[target->child_count++] = source;
    if (has_name) old_owner->named[source_slot.index].visible = false;
    source->owner_pinned = !has_name;
    return LEEL_BLOCK_OK;
}

static LeelBlockStatus define_named(LeelBlock *block, const char *name,
                                    const LeelValue *value, bool replace)
{
    size_t length;
    char *copy;
    LeelValue retained = LEEL_VALUE_INIT;
    LeelBlockSlotRef existing;
    LeelBlockStatus status;
    size_t previous_visible = SIZE_MAX;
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
    status = leel_block_find_name(block, name, &existing);
    if (status == LEEL_BLOCK_OK && !replace) {
        return LEEL_BLOCK_DUPLICATE_NAME;
    }
    if (status == LEEL_BLOCK_OK) previous_visible = existing.index;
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
    /* Retain and reserve first so a failed replacement leaves the old binding visible. */
    memcpy(copy, name, length + 1);
    block->named[block->named_count] = (LeelNamedValue){ copy, retained, true, previous_visible };
    if (previous_visible != SIZE_MAX) block->named[previous_visible].visible = false;
    block->named_count++;
    return LEEL_BLOCK_OK;
}

LeelBlockStatus leel_block_define(LeelBlock *block, const char *name, const LeelValue *value)
{
    return define_named(block, name, value, false);
}

LeelBlockStatus leel_block_publish(LeelBlock *block, const char *name, const LeelValue *value)
{
    return define_named(block, name, value, true);
}

LeelBlockCheckpoint leel_block_checkpoint(const LeelBlock *block)
{
    return (LeelBlockCheckpoint){ block != NULL ? block->named_count : 0 };
}

LeelBlockStatus leel_block_rollback(LeelBlock *block, LeelBlockCheckpoint checkpoint)
{
    size_t index;

    if (block == NULL || !block->alive || checkpoint.named_count > block->named_count) {
        return LEEL_BLOCK_INVALID_ARGUMENT;
    }
    for (index = block->named_count; index > checkpoint.named_count; index--) {
        LeelNamedValue *entry = &block->named[index - 1];
        if (entry->previous_visible != SIZE_MAX) {
            block->named[entry->previous_visible].visible = true;
        }
        free(entry->name);
        leel_value_clear(&entry->value);
        entry->visible = false;
    }
    block->named_count = checkpoint.named_count;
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
    index = block->named_count;
    while (index != 0) {
        index--;
        if (block->named[index].visible && strcmp(block->named[index].name, name) == 0) {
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
