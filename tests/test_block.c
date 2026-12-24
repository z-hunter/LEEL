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

static void test_cross_owner_and_cycles_are_rejected(void)
{
    LeelBlock left;
    LeelBlock right;
    LeelValue child = LEEL_VALUE_INIT;
    LeelValue self = LEEL_VALUE_INIT;

    check(leel_block_init(&left, 0) == LEEL_BLOCK_OK, "initialize left Root");
    check(leel_block_init(&right, 0) == LEEL_BLOCK_OK, "initialize right Root");
    check(leel_block_create_child(&left, &child) == LEEL_BLOCK_OK, "create left-owned child");
    check(leel_block_define(&right, "foreign", &child) == LEEL_BLOCK_CROSS_OWNER,
          "cross-owner attachment is rejected");
    check(leel_value_copy(&child, &self), "retain child for cycle check");
    check(leel_block_define(child.as.block, "self", &self) == LEEL_BLOCK_OWNERSHIP_CYCLE,
          "self ownership cycle is rejected");
    leel_value_clear(&self);
    leel_value_clear(&child);
    leel_block_destroy(&left);
    leel_block_destroy(&right);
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
    test_cross_owner_and_cycles_are_rejected();
    test_rejected_builds_release_temporary_children();
    puts("Block tests passed");
    return EXIT_SUCCESS;
}
