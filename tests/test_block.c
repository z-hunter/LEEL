#include "block.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void check(bool condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        exit(EXIT_FAILURE);
    }
}

static LeelValue read_slot(const LeelBlock *block, LeelBlockSlotRef slot)
{
    LeelValue result = LEEL_VALUE_INIT;

    check(leel_block_read(block, slot, &result) == LEEL_BLOCK_OK, "read slot");
    return result;
}

static void test_separate_ordered_names_and_one_based_numeric_values(void)
{
    LeelBlock root;
    LeelBlockSlotRef slot;
    LeelValue first = leel_value_int(10);
    LeelValue named = leel_value_int(120);
    LeelValue second = leel_value_int(20);
    LeelValue result;

    check(leel_block_init(&root, 0) == LEEL_BLOCK_OK, "initialize Root as an ordinary Block");
    check(root.lexical_parent == 0, "Root uses ordinary Block initialization without a parent");
    check(leel_block_append(&root, &first) == LEEL_BLOCK_OK, "append first numeric value");
    check(leel_block_define(&root, "x", &named) == LEEL_BLOCK_OK, "define named value");
    check(leel_block_append(&root, &second) == LEEL_BLOCK_OK, "append second numeric value");
    check(root.named_count == 1, "one named slot");
    check(root.numeric_count == 2, "two numeric slots independent of names");
    check(leel_block_find_numeric(&root, 1, &slot) == LEEL_BLOCK_OK, "find first numeric slot");
    result = read_slot(&root, slot);
    check(result.type == LEEL_VALUE_INT && result.as.integer == 10, "numeric index 1 returns first value");
    leel_value_clear(&result);
    check(leel_block_find_numeric(&root, 2, &slot) == LEEL_BLOCK_OK, "find second numeric slot");
    result = read_slot(&root, slot);
    check(result.type == LEEL_VALUE_INT && result.as.integer == 20, "numeric index 2 ignores named slot");
    leel_value_clear(&result);
    check(leel_block_find_name(&root, "x", &slot) == LEEL_BLOCK_OK, "find named slot");
    result = read_slot(&root, slot);
    check(result.type == LEEL_VALUE_INT && result.as.integer == 120, "named slot returns its value");
    leel_value_clear(&result);
    check(leel_block_find_numeric(&root, 0, &slot) == LEEL_BLOCK_OUT_OF_RANGE, "numeric index 0 is invalid");
    leel_block_destroy(&root);
}

static void test_fixed_slot_references_and_duplicate_rejection(void)
{
    LeelBlock root;
    LeelBlock other_root;
    LeelBlockSlotRef named_slot;
    LeelBlockSlotRef numeric_slot;
    LeelValue first = leel_value_int(7);
    LeelValue other = leel_value_int(8);
    LeelValue result;
    size_t index;

    check(leel_block_init(&root, 0) == LEEL_BLOCK_OK, "initialize Root");
    check(leel_block_define(&root, "stable", &first) == LEEL_BLOCK_OK, "define stable slot");
    check(leel_block_append(&root, &first) == LEEL_BLOCK_OK, "append stable numeric slot");
    check(root.named_count == 1 && strcmp(root.named[0].name, "stable") == 0,
          "named catalog preserves insertion order");
    check(leel_block_find_name(&root, "stable", &named_slot) == LEEL_BLOCK_OK, "resolve named binding");
    check(leel_block_find_numeric(&root, 1, &numeric_slot) == LEEL_BLOCK_OK, "resolve numeric binding");
    check(named_slot.kind == LEEL_BLOCK_SLOT_NAMED && numeric_slot.kind == LEEL_BLOCK_SLOT_NUMERIC,
          "slot references distinguish named and numeric spaces");
    for (index = 0; index < 32; index++) {
        char name[32];
        (void)snprintf(name, sizeof(name), "field-%lu", (unsigned long)index);
        check(leel_block_define(&root, name, &other) == LEEL_BLOCK_OK, "grow named storage");
        check(leel_block_append(&root, &other) == LEEL_BLOCK_OK, "grow numeric storage");
    }
    check(strcmp(root.named[1].name, "field-0") == 0, "catalog keeps insertion order while growing");
    result = read_slot(&root, named_slot);
    check(result.type == LEEL_VALUE_INT && result.as.integer == 7, "named slot binding survives growth");
    leel_value_clear(&result);
    result = read_slot(&root, numeric_slot);
    check(result.type == LEEL_VALUE_INT && result.as.integer == 7, "numeric slot binding survives growth");
    leel_value_clear(&result);
    check(leel_block_define(&root, "stable", &other) == LEEL_BLOCK_DUPLICATE_NAME,
          "duplicate name rejected");
    check(leel_block_find_name(&root, "stable", &named_slot) == LEEL_BLOCK_OK, "duplicate rejection preserves slot");
    result = read_slot(&root, named_slot);
    check(result.type == LEEL_VALUE_INT && result.as.integer == 7, "duplicate rejection preserves value");
    leel_value_clear(&result);
    check(leel_block_init(&other_root, 0) == LEEL_BLOCK_OK, "initialize second Root");
    check(leel_block_read(&other_root, named_slot, &result) == LEEL_BLOCK_INVALID_ARGUMENT,
          "fixed slot binding cannot be applied to a different Block");
    leel_block_destroy(&other_root);
    leel_block_destroy(&root);
}

static void test_code_is_read_as_data(void)
{
    LeelBlock block;
    LeelBlockSlotRef slot;
    LeelValue code = leel_value_primitive_code(5678);
    LeelValue result;

    check(leel_block_init(&block, 0) == LEEL_BLOCK_OK, "initialize Block");
    check(leel_block_append(&block, &code) == LEEL_BLOCK_OK, "append Code value");
    check(leel_block_find_numeric(&block, 1, &slot) == LEEL_BLOCK_OK, "find Code slot");
    result = read_slot(&block, slot);
    check(result.type == LEEL_VALUE_CODE && result.as.code.opcode == LEEL_CODE_PRIMITIVE
          && result.as.code.operand == UINT64_C(5678),
          "reading Code returns its value without execution");
    leel_value_clear(&result);
    leel_block_destroy(&block);
}

static void test_owner_invalidation_and_same_owner_aliases(void)
{
    LeelBlock root;
    LeelValue child = LEEL_VALUE_INIT;
    LeelValue nested = LEEL_VALUE_INIT;
    LeelValue alias = LEEL_VALUE_INIT;
    LeelValue nested_alias = LEEL_VALUE_INIT;
    LeelValue from_slot = LEEL_VALUE_INIT;
    LeelValue dead_copy = LEEL_VALUE_INIT;
    LeelValue fresh = LEEL_VALUE_INIT;
    LeelBlockSlotRef slot;
    uint64_t child_id;

    check(leel_block_init(&root, 0) == LEEL_BLOCK_OK, "initialize owner Root");
    check(leel_block_create_child(&root, &child) == LEEL_BLOCK_OK, "create child Block");
    child_id = child.as.block->id;
    check(leel_block_create_child(child.as.block, &nested) == LEEL_BLOCK_OK,
          "create nested child Block");
    check(leel_block_define(child.as.block, "nested", &nested) == LEEL_BLOCK_OK,
          "parent slot retains nested child");
    check(leel_value_copy_for_stack(&nested, &nested_alias),
          "retain nested stack alias and its owner lease");
    leel_value_clear(&nested);
    check(leel_block_define(&root, "item", &child) == LEEL_BLOCK_OK, "owner slot retains child");
    check(leel_block_define(&root, "alias", &child) == LEEL_BLOCK_OK, "same-owner alias is allowed");
    check(leel_value_copy(&child, &alias), "retain external child alias");
    leel_value_clear(&child);
    check(leel_block_find_name(&root, "item", &slot) == LEEL_BLOCK_OK, "find owner-held child");
    check(leel_block_read(&root, slot, &from_slot) == LEEL_BLOCK_OK, "read owner-held child");
    check(from_slot.type == LEEL_VALUE_BLOCK && from_slot.as.block == alias.as.block,
          "same-owner alias preserves Block identity");
    leel_value_clear(&from_slot);
    check(leel_block_is_alive(alias.as.block), "catalog slot keeps child alive after temporary release");

    leel_block_destroy(&root);
    check(!leel_block_is_alive(alias.as.block), "owner destruction invalidates external child alias");
    check(!leel_block_is_alive(nested_alias.as.block), "owner destruction cascades through descendants");
    check(leel_block_read(alias.as.block, slot, &dead_copy) == LEEL_BLOCK_INVALIDATED,
          "invalidated alias cannot read former payload");
    check(leel_value_copy(&alias, &dead_copy), "copy of invalidated alias remains safe");
    check(dead_copy.as.block == alias.as.block && !leel_block_is_alive(dead_copy.as.block),
          "dead alias copy preserves identity and invalid state");
    leel_value_clear(&alias);
    leel_value_clear(&nested_alias);
    leel_value_clear(&dead_copy);
    check(leel_block_init(&root, 0) == LEEL_BLOCK_OK, "initialize Root after prior destruction");
    check(leel_block_create_child(&root, &fresh) == LEEL_BLOCK_OK, "create replacement child");
    check(fresh.as.block->id > child_id, "destroyed Block ID is never reused");
    leel_value_clear(&fresh);
    leel_block_destroy(&root);
}

static void test_cross_owner_references_are_weak(void)
{
    LeelBlock left;
    LeelBlock right;
    LeelValue child = LEEL_VALUE_INIT;
    LeelValue other = LEEL_VALUE_INIT;
    LeelValue reference = LEEL_VALUE_INIT;
    LeelValue self = LEEL_VALUE_INIT;
    LeelBlockSlotRef slot;
    uint64_t child_id;

    check(leel_block_init(&left, 0) == LEEL_BLOCK_OK, "initialize left Root");
    check(leel_block_init(&right, 0) == LEEL_BLOCK_OK, "initialize right Root");
    check(leel_block_create_child(&left, &child) == LEEL_BLOCK_OK, "create left-owned child");
    check(leel_block_create_child(&right, &other) == LEEL_BLOCK_OK,
          "create right-owned child");
    check(leel_block_define(&right, "local", &other) == LEEL_BLOCK_OK,
          "retain a local child through its owner catalog");
    child_id = child.as.block->id;
    check(leel_block_define(&right, "foreign", &child) == LEEL_BLOCK_OK,
          "allow a cross-owner weak reference");
    check(leel_block_define(&left, "foreign", &other) == LEEL_BLOCK_OK,
          "allow the reverse cross-owner weak reference");
    check(child.as.block->owner == &left, "weak reference does not change ownership");
    check(leel_block_find_name(&right, "foreign", &slot) == LEEL_BLOCK_OK,
          "find the cross-owner reference");
    check(leel_block_read(&right, slot, &reference) == LEEL_BLOCK_OK
              && reference.type == LEEL_VALUE_BLOCK && reference.as.block == child.as.block,
          "read the same identity through a cross-owner reference");
    check(leel_value_copy(&child, &self), "retain child for cycle check");
    check(leel_block_define(child.as.block, "self", &self) == LEEL_BLOCK_OWNERSHIP_CYCLE,
          "self ownership cycle is rejected");
    leel_value_clear(&self);
    leel_value_clear(&child);
    leel_value_clear(&other);
    leel_block_destroy(&left);
    check(right.alive && !leel_block_is_alive(reference.as.block),
          "mutual weak references do not retain the destroyed owner’s target");
    check(right.child_count == 1 && leel_block_is_alive(
              right.children[0]),
          "the other owner and its local child survive target destruction");
    leel_value_clear(&reference);
    check(leel_block_create_child(&right, &child) == LEEL_BLOCK_OK
              && child.as.block->id > child_id,
          "expired weak target is never confused with a later child");
    leel_value_clear(&child);
    leel_block_destroy(&right);
}

static void test_named_move_preserves_identity_and_rejects_collision(void)
{
    LeelBlock root;
    LeelValue source_owner = LEEL_VALUE_INIT;
    LeelValue target_owner = LEEL_VALUE_INIT;
    LeelValue source = LEEL_VALUE_INIT;
    LeelValue occupant = LEEL_VALUE_INIT;
    LeelValue collision_source_owner = LEEL_VALUE_INIT;
    LeelValue collision_target_owner = LEEL_VALUE_INIT;
    LeelValue collision_source = LEEL_VALUE_INIT;
    LeelValue collision_occupant = LEEL_VALUE_INIT;
    LeelValue from_target = LEEL_VALUE_INIT;
    LeelValue replacement = leel_value_int(2);
    LeelBlockCheckpoint checkpoint;
    LeelBlockSlotRef source_slot;
    LeelBlockSlotRef target_slot;
    uint64_t source_id;
    uint64_t occupant_id;
    uint64_t collision_source_id;

    check(leel_block_init(&root, 0) == LEEL_BLOCK_OK, "initialize move Root");
    check(leel_block_create_child(&root, &source_owner) == LEEL_BLOCK_OK,
          "create source owner");
    check(leel_block_create_child(&root, &target_owner) == LEEL_BLOCK_OK,
          "create target owner");
    check(leel_block_create_child(source_owner.as.block, &source) == LEEL_BLOCK_OK,
          "create named move source");
    source_id = source.as.block->id;
    check(leel_block_define(source_owner.as.block, "child", &source) == LEEL_BLOCK_OK,
          "bind source under its owner");
    check(leel_block_move(source.as.block, target_owner.as.block) == LEEL_BLOCK_OK,
          "move a named child to another owner");
    check(source.as.block->id == source_id && source.as.block->owner == target_owner.as.block,
          "named move preserves identity and changes owner");
    check(leel_block_find_name(source_owner.as.block, "child", &source_slot)
              == LEEL_BLOCK_NOT_FOUND,
          "named move removes the old current binding");
    check(leel_block_find_name(target_owner.as.block, "child", &target_slot) == LEEL_BLOCK_OK
              && leel_block_read(target_owner.as.block, target_slot, &from_target) == LEEL_BLOCK_OK
              && from_target.as.block == source.as.block,
          "named move publishes the same object under the target owner");
    leel_value_clear(&from_target);

    checkpoint = leel_block_checkpoint(source_owner.as.block);
    check(leel_block_publish(source_owner.as.block, "child", &replacement) == LEEL_BLOCK_OK,
          "publish a new source binding after the moved slot became historical");
    check(leel_block_rollback(source_owner.as.block, checkpoint) == LEEL_BLOCK_OK,
          "roll back publication over the hidden historical slot");
    check(leel_block_find_name(source_owner.as.block, "child", &source_slot)
              == LEEL_BLOCK_NOT_FOUND
              && leel_block_find_name(target_owner.as.block, "child", &target_slot)
                  == LEEL_BLOCK_OK,
          "rollback does not resurrect the moved historical binding");

    check(leel_block_create_child(&root, &collision_source_owner) == LEEL_BLOCK_OK,
          "create second source owner for collision test");
    check(leel_block_create_child(&root, &collision_target_owner) == LEEL_BLOCK_OK,
          "create second target owner for collision test");
    check(leel_block_create_child(collision_source_owner.as.block, &collision_source)
              == LEEL_BLOCK_OK,
          "create second move source");
    collision_source_id = collision_source.as.block->id;
    check(leel_block_define(collision_source_owner.as.block, "child", &collision_source)
              == LEEL_BLOCK_OK,
          "bind second move source");
    check(leel_block_create_child(collision_target_owner.as.block, &collision_occupant)
              == LEEL_BLOCK_OK,
          "create a target name collision");
    occupant_id = collision_occupant.as.block->id;
    check(leel_block_define(collision_target_owner.as.block, "child", &collision_occupant)
              == LEEL_BLOCK_OK,
          "bind the existing target name");
    check(leel_block_move(collision_source.as.block, collision_target_owner.as.block)
              == LEEL_BLOCK_DUPLICATE_NAME,
          "reject moving an object into an occupied name");
    check(collision_source.as.block->owner == collision_source_owner.as.block
              && collision_source.as.block->id == collision_source_id
              && collision_occupant.as.block->id == occupant_id,
          "collision failure leaves both objects and their owners unchanged");
    check(leel_block_find_name(collision_source_owner.as.block, "child", &source_slot)
              == LEEL_BLOCK_OK
              && leel_block_find_name(collision_target_owner.as.block, "child", &target_slot)
                  == LEEL_BLOCK_OK,
          "collision failure preserves both visible bindings");

    leel_value_clear(&source);
    leel_value_clear(&occupant);
    leel_value_clear(&collision_source);
    leel_value_clear(&collision_occupant);
    leel_value_clear(&target_owner);
    leel_value_clear(&source_owner);
    leel_value_clear(&collision_target_owner);
    leel_value_clear(&collision_source_owner);
    leel_block_destroy(&root);
}

static void test_anonymous_move_is_pinned_by_new_owner(void)
{
    LeelBlock root;
    LeelValue source_owner = LEEL_VALUE_INIT;
    LeelValue target_owner = LEEL_VALUE_INIT;
    LeelValue anonymous = LEEL_VALUE_INIT;
    LeelBlock *moved;

    check(leel_block_init(&root, 0) == LEEL_BLOCK_OK, "initialize anonymous move Root");
    check(leel_block_create_child(&root, &source_owner) == LEEL_BLOCK_OK,
          "create anonymous source owner");
    check(leel_block_create_child(&root, &target_owner) == LEEL_BLOCK_OK,
          "create anonymous target owner");
    check(leel_block_create_child(source_owner.as.block, &anonymous) == LEEL_BLOCK_OK,
          "create anonymous owned Block");
    moved = anonymous.as.block;
    check(leel_block_move(moved, target_owner.as.block) == LEEL_BLOCK_OK,
          "move an anonymous Block to its new owner");
    leel_value_clear(&anonymous);
    check(leel_block_is_alive(moved) && moved->owner == target_owner.as.block
              && target_owner.as.block->child_count == 1,
          "new owner retains the anonymous Block after its stack reference is released");
    leel_value_clear(&target_owner);
    leel_value_clear(&source_owner);
    leel_block_destroy(&root);
}

static void test_anonymous_root_copy_requires_explicit_move(void)
{
    LeelBlock root;
    LeelValue prototype = LEEL_VALUE_INIT;
    LeelValue transient = LEEL_VALUE_INIT;
    LeelValue moved = LEEL_VALUE_INIT;
    LeelBlock *moved_block;
    uint64_t moved_id;
    size_t child_count;

    check(leel_block_init(&root, 0) == LEEL_BLOCK_OK, "initialize Root copy owner");
    check(leel_block_create_child(&root, &prototype) == LEEL_BLOCK_OK,
          "create Root copy prototype");
    check(leel_block_clone(prototype.as.block, &root, &transient) == LEEL_BLOCK_OK,
          "create transient Root copy");
    child_count = root.child_count;
    leel_value_clear(&transient);
    check(root.child_count + 1 == child_count,
          "unmoved temporary Root copy is released with its last stack reference");

    check(leel_block_clone(prototype.as.block, &root, &moved) == LEEL_BLOCK_OK,
          "create second temporary Root copy");
    moved_block = moved.as.block;
    moved_id = moved_block->id;
    check(leel_block_move(moved_block, &root) == LEEL_BLOCK_OK,
          "explicitly transfer the copy to Root ownership");
    leel_value_clear(&moved);
    check(leel_block_is_alive(moved_block) && moved_block->owner == &root
              && moved_block->id == moved_id,
          "explicit Root transfer preserves identity after stack release");
    leel_value_clear(&prototype);
    leel_block_destroy(&root);
}

static void test_move_capacity_failure_is_atomic(void)
{
    LeelBlock root;
    LeelValue source_owner = LEEL_VALUE_INIT;
    LeelValue target_owner = LEEL_VALUE_INIT;
    LeelValue source = LEEL_VALUE_INIT;
    LeelBlockSlotRef slot;
    size_t target_children;
    uint64_t source_id;

    check(leel_block_init(&root, 0) == LEEL_BLOCK_OK, "initialize failed move Root");
    check(leel_block_create_child(&root, &source_owner) == LEEL_BLOCK_OK,
          "create failed move source owner");
    check(leel_block_create_child(&root, &target_owner) == LEEL_BLOCK_OK,
          "create failed move target owner");
    check(leel_block_create_child(source_owner.as.block, &source) == LEEL_BLOCK_OK,
          "create source for failed move");
    source_id = source.as.block->id;
    check(leel_block_define(source_owner.as.block, "child", &source) == LEEL_BLOCK_OK,
          "name source for failed move");
    target_children = target_owner.as.block->child_count;

    /* Exercise the reserve overflow path without relying on allocator failure injection. */
    target_owner.as.block->child_count = SIZE_MAX;
    check(leel_block_move(source.as.block, target_owner.as.block) == LEEL_BLOCK_OUT_OF_MEMORY,
          "reject a move when destination ownership storage cannot grow");
    target_owner.as.block->child_count = target_children;

    check(source.as.block->id == source_id && source.as.block->owner == source_owner.as.block
              && source_owner.as.block->child_count == 1
              && target_owner.as.block->child_count == target_children,
          "capacity failure preserves identity and both ownership trees");
    check(leel_block_find_name(source_owner.as.block, "child", &slot) == LEEL_BLOCK_OK,
          "capacity failure preserves the source binding");

    leel_value_clear(&source);
    leel_value_clear(&target_owner);
    leel_value_clear(&source_owner);
    leel_block_destroy(&root);
}

static void test_move_rejects_root_and_own_descendant(void)
{
    LeelBlock root;
    LeelValue source = LEEL_VALUE_INIT;
    LeelValue descendant = LEEL_VALUE_INIT;
    LeelBlock *source_block;
    LeelBlock *descendant_block;

    check(leel_block_init(&root, 0) == LEEL_BLOCK_OK, "initialize invalid move Root");
    check(leel_block_create_child(&root, &source) == LEEL_BLOCK_OK,
          "create move source under Root");
    source_block = source.as.block;
    check(leel_block_create_child(source_block, &descendant) == LEEL_BLOCK_OK,
          "create descendant move target");
    descendant_block = descendant.as.block;
    check(leel_block_move(source_block, descendant_block) == LEEL_BLOCK_OWNERSHIP_CYCLE,
          "reject moving an object into its own subtree");
    check(leel_block_move(&root, source_block) == LEEL_BLOCK_READ_ONLY,
          "reject moving Root into a child");
    check(source_block->owner == &root && descendant_block->owner == source_block,
          "invalid moves preserve the original ownership tree");

    leel_value_clear(&descendant);
    leel_value_clear(&source);
    leel_block_destroy(&root);
}

static void test_clone_remaps_internal_references_and_preserves_external_ones(void)
{
    LeelBlock root;
    LeelValue prototype = LEEL_VALUE_INIT;
    LeelValue child = LEEL_VALUE_INIT;
    LeelValue external = LEEL_VALUE_INIT;
    LeelValue copy = LEEL_VALUE_INIT;
    LeelValue original_child = LEEL_VALUE_INIT;
    LeelValue copied_child = LEEL_VALUE_INIT;
    LeelValue alias = LEEL_VALUE_INIT;
    LeelValue external_copy = LEEL_VALUE_INIT;
    LeelValue copied_state = LEEL_VALUE_INIT;
    LeelValue code;
    LeelBlockSlotRef child_slot;
    LeelBlockSlotRef value_slot;
    LeelBlockSlotRef copied_value_slot;
    LeelBlockSlotRef alias_slot;
    LeelBlockSlotRef external_slot;
    LeelContract contract = LEEL_CONTRACT_INIT;
    uint64_t original_id;

    check(leel_block_init(&root, 0) == LEEL_BLOCK_OK, "initialize clone Root");
    check(leel_block_create_child(&root, &prototype) == LEEL_BLOCK_OK,
          "create clone prototype");
    check(leel_block_create_child(&root, &external) == LEEL_BLOCK_OK,
          "create external clone target");
    check(leel_block_create_child(prototype.as.block, &child) == LEEL_BLOCK_OK,
          "create prototype-owned child");
    original_id = child.as.block->id;
    {
        LeelValue value = leel_value_int(7);
        check(leel_block_define(child.as.block, "value", &value) == LEEL_BLOCK_OK,
              "define nested prototype state");
    }
    check(leel_block_define(prototype.as.block, "child", &child) == LEEL_BLOCK_OK,
          "bind nested prototype child");
    check(leel_block_define(prototype.as.block, "alias", &child) == LEEL_BLOCK_OK,
          "bind an alias to the same nested child");
    check(leel_block_define(prototype.as.block, "external", &external) == LEEL_BLOCK_OK,
          "bind a reference outside the copied ownership tree");
    check(leel_block_find_name(child.as.block, "value", &value_slot) == LEEL_BLOCK_OK,
          "resolve nested value for prototype Code");
    code = leel_value_slot_code(value_slot.owner_id, (uint8_t)value_slot.kind, value_slot.index);
    check(leel_block_append(prototype.as.block, &code) == LEEL_BLOCK_OK,
          "append Code bound to the nested prototype child");

    contract.outputs = (LeelValueType *)malloc(sizeof(*contract.outputs));
    check(contract.outputs != NULL, "allocate prototype contract output");
    contract.output_count = contract.output_capacity = 1;
    contract.outputs[0] = LEEL_VALUE_INT;
    check(leel_block_set_contract(prototype.as.block, &contract) == LEEL_BLOCK_OK,
          "attach prototype contract");

    check(leel_block_clone(prototype.as.block, &root, &copy) == LEEL_BLOCK_OK,
          "deep-copy a prototype into Root");
    check(copy.as.block != prototype.as.block && copy.as.block->id != prototype.as.block->id,
          "clone has a new Block identity");
    check(copy.as.block->owner == &root,
          "clone belongs to the owner selected by the caller");
    check(copy.as.block->has_contract && copy.as.block->contract.output_count == 1
              && copy.as.block->contract.outputs[0] == LEEL_VALUE_INT,
          "clone preserves the contract");
    check(leel_block_find_name(copy.as.block, "child", &child_slot) == LEEL_BLOCK_OK
              && leel_block_read(copy.as.block, child_slot, &copied_child) == LEEL_BLOCK_OK
              && copied_child.type == LEEL_VALUE_BLOCK
              && copied_child.as.block->id != original_id,
          "clone creates a new identity for its nested owned child");
    check(leel_block_find_name(copy.as.block, "alias", &alias_slot) == LEEL_BLOCK_OK
              && leel_block_read(copy.as.block, alias_slot, &alias) == LEEL_BLOCK_OK
              && alias.as.block == copied_child.as.block,
          "internal aliases remap to the one corresponding copied child");
    check(leel_block_find_name(copy.as.block, "external", &external_slot) == LEEL_BLOCK_OK
              && leel_block_read(copy.as.block, external_slot, &external_copy) == LEEL_BLOCK_OK
              && external_copy.as.block == external.as.block,
          "external weak references keep their original target");
    check(copy.as.block->numeric_count == 1
              && copy.as.block->numeric[0].as.code.opcode == LEEL_CODE_READ_SLOT
              && copy.as.block->numeric[0].as.code.operand == copied_child.as.block->id,
          "Code references to the copied subtree remap to its new owner ID");

    check(leel_block_find_name(child.as.block, "value", &value_slot) == LEEL_BLOCK_OK,
          "resolve original nested state");
    check(leel_block_find_name(copied_child.as.block, "value", &copied_value_slot)
              == LEEL_BLOCK_OK,
          "resolve copied nested state");
    check(leel_block_read(child.as.block, value_slot, &original_child) == LEEL_BLOCK_OK,
          "read original nested state");
    check(original_child.type == LEEL_VALUE_INT && original_child.as.integer == 7,
          "original nested state is preserved after cloning");
    leel_value_clear(&original_child);
    {
        LeelValue replacement = leel_value_int(99);
        check(leel_block_write(copied_child.as.block, copied_value_slot, &replacement)
                  == LEEL_BLOCK_OK,
              "mutate the copied nested state");
    }
    check(leel_block_read(child.as.block, value_slot, &original_child) == LEEL_BLOCK_OK
              && original_child.type == LEEL_VALUE_INT && original_child.as.integer == 7,
          "copy mutation does not change the prototype");
    check(leel_block_read(copied_child.as.block, copied_value_slot, &copied_state)
              == LEEL_BLOCK_OK && copied_state.as.integer == 99,
          "copy keeps its independent mutation");
    leel_value_clear(&copied_state);
    leel_value_clear(&original_child);

    leel_value_clear(&external_copy);
    leel_value_clear(&alias);
    leel_value_clear(&copied_child);
    leel_value_clear(&copy);
    leel_value_clear(&external);
    leel_value_clear(&child);
    leel_value_clear(&prototype);
    leel_block_destroy(&root);
}

static void test_rejected_builds_release_temporary_children(void)
{
    LeelBlock root;
    LeelValue temporary = LEEL_VALUE_INIT;
    LeelValue value = leel_value_int(1);
    size_t index;

    check(leel_block_init(&root, 0) == LEEL_BLOCK_OK, "initialize cleanup Root");
    for (index = 0; index < 1000; index++) {
        LeelBlock *child_block;
        check(leel_block_create_child(&root, &temporary) == LEEL_BLOCK_OK,
              "create temporary child during rejected build");
        child_block = temporary.as.block;
        check(leel_block_define(child_block, "x", &value) == LEEL_BLOCK_OK,
              "build temporary child field");
        check(leel_block_define(child_block, "x", &value) == LEEL_BLOCK_DUPLICATE_NAME,
              "reject duplicate field while building temporary child");
        leel_value_clear(&temporary);
        check(root.child_count == 0, "last temporary hold releases rejected child tree");
    }
    leel_block_destroy(&root);
}

int main(void)
{
    test_separate_ordered_names_and_one_based_numeric_values();
    test_fixed_slot_references_and_duplicate_rejection();
    test_code_is_read_as_data();
    test_owner_invalidation_and_same_owner_aliases();
    test_cross_owner_references_are_weak();
    test_named_move_preserves_identity_and_rejects_collision();
    test_anonymous_move_is_pinned_by_new_owner();
    test_anonymous_root_copy_requires_explicit_move();
    test_move_capacity_failure_is_atomic();
    test_move_rejects_root_and_own_descendant();
    test_clone_remaps_internal_references_and_preserves_external_ones();
    test_rejected_builds_release_temporary_children();
    puts("Block tests passed");
    return EXIT_SUCCESS;
}
