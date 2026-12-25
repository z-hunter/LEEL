#include "execute.h"
#include "eval.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void check(bool condition, const char *message)
{
    if (!condition) {
        (void)fprintf(stderr, "FAIL: %s\n", message);
        exit(1);
    }
}

static char *copy_name(const char *source)
{
    size_t length = strlen(source);
    char *result = (char *)malloc(length + 1);
    if (result != NULL) memcpy(result, source, length + 1);
    return result;
}

static void set_contract(LeelBlock *block, bool named_input)
{
    LeelContract contract = LEEL_CONTRACT_INIT;

    contract.inputs = (LeelContractInput *)calloc(1, sizeof(*contract.inputs));
    contract.outputs = (LeelValueType *)malloc(sizeof(*contract.outputs));
    check(contract.inputs != NULL && contract.outputs != NULL, "allocate test contract");
    contract.input_count = contract.input_capacity = 1;
    contract.inputs[0].name = named_input ? copy_name("x") : NULL;
    contract.inputs[0].type = LEEL_VALUE_INT;
    contract.output_count = contract.output_capacity = 1;
    contract.outputs[0] = LEEL_VALUE_INT;
    check(!named_input || contract.inputs[0].name != NULL, "copy local input name");
    check(leel_block_set_contract(block, &contract) == LEEL_BLOCK_OK,
          "attach runtime call contract");
}

static LeelBlock *create_child(LeelBlock *owner, LeelValue *value)
{
    check(leel_block_create_child(owner, value) == LEEL_BLOCK_OK, "create test Block");
    return value->as.block;
}

static void test_named_input_and_nested_call(void)
{
    LeelVm vm;
    LeelValue inner_value = LEEL_VALUE_INIT;
    LeelValue outer_value = LEEL_VALUE_INIT;
    LeelBlockSlotRef inner_slot;
    LeelValue code;

    leel_vm_init(&vm);
    {
        LeelBlock *inner = create_child(&vm.root, &inner_value);
        set_contract(inner, false);
        check(leel_block_define(&vm.root, "inner", &inner_value) == LEEL_BLOCK_OK,
              "bind inner contracted Block");
        check(leel_block_find_name(&vm.root, "inner", &inner_slot) == LEEL_BLOCK_OK,
              "resolve inner call target slot");
    }
    {
        LeelBlock *outer = create_child(&vm.root, &outer_value);
        set_contract(outer, true);
        code = leel_value_local_code(0);
        check(leel_block_append(outer, &code) == LEEL_BLOCK_OK, "append named local read");
        code = leel_value_slot_operation_code(LEEL_CODE_CALL_SLOT, inner_slot.owner_id,
                                              (uint8_t)inner_slot.kind, inner_slot.index);
        check(leel_block_append(outer, &code) == LEEL_BLOCK_OK, "append nested call");
    }
    check(leel_vm_push(&vm, &(LeelValue){ .type = LEEL_VALUE_INT, .as.integer = 99 }),
          "push caller prefix");
    check(leel_vm_push(&vm, &(LeelValue){ .type = LEEL_VALUE_INT, .as.integer = 42 }),
          "push named input");
    check(leel_execute_block(&vm, outer_value.as.block, stdout),
          "execute named local and nested positional call");
    check(vm.size == 2 && vm.values[0].as.integer == 99 && vm.values[1].as.integer == 42,
          "nested call preserves lower caller values and returns one output");
    leel_value_clear(&inner_value);
    leel_value_clear(&outer_value);
    leel_vm_destroy(&vm);
}

static void test_failure_restores_only_input_suffix(void)
{
    LeelVm vm;
    LeelValue block_value = LEEL_VALUE_INIT;
    LeelBlock *block;
    LeelValue code;

    leel_vm_init(&vm);
    block = create_child(&vm.root, &block_value);
    set_contract(block, true);
    code = leel_value_local_code(0);
    check(leel_block_append(block, &code) == LEEL_BLOCK_OK, "append input read before failure");
    code = leel_value_int(INT64_MAX);
    check(leel_block_append(block, &code) == LEEL_BLOCK_OK, "append overflow operand");
    code = leel_value_primitive_code(3);
    check(leel_block_append(block, &code) == LEEL_BLOCK_OK, "append integer addition");
    check(leel_vm_push(&vm, &(LeelValue){ .type = LEEL_VALUE_INT, .as.integer = 99 }),
          "push value below call frame");
    check(leel_vm_push(&vm, &(LeelValue){ .type = LEEL_VALUE_INT, .as.integer = 42 }),
          "push call input");
    check(!leel_execute_block(&vm, block, stdout), "reject overflowing runtime call");
    check(vm.size == 2 && vm.values[0].as.integer == 99 && vm.values[1].as.integer == 42,
          "restore input suffix and preserve lower caller value after failure");
    check(vm.diagnostic.category == LEEL_ERROR_INTEGER_OVERFLOW,
          "preserve runtime diagnostic through frame rollback");
    leel_value_clear(&block_value);
    leel_vm_destroy(&vm);
}

static void test_nested_inferred_execute_releases_owner_chain(void)
{
    static const char source[] = "{ { { { 1 } } } } execute execute execute execute drop";
    LeelVm vm;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, sizeof(source) - 1, stdout, false) == LEEL_EVAL_OK,
          "execute a four-level inferred Block chain");
    check(vm.size == 0, "nested execution consumes its final scalar output");
    check(vm.root.child_count == 0,
          "owner leases release every anonymous Block after the final output is dropped");
    leel_vm_destroy(&vm);
}

static void test_failed_uncontracted_execute_rolls_back_after_stack_growth(void)
{
    enum { PUSH_COUNT = 64 };
    LeelVm vm;
    LeelValue block_value = LEEL_VALUE_INIT;
    LeelValue value;
    LeelBlock *block;
    size_t initial_capacity;
    size_t index;

    leel_vm_init(&vm);
    block = create_child(&vm.root, &block_value);
    for (index = 0; index < PUSH_COUNT; index++) {
        value = leel_value_int((int64_t)index);
        check(leel_block_append(block, &value) == LEEL_BLOCK_OK,
              "append values that grow the execute stack");
    }
    value = leel_value_int(1);
    check(leel_block_append(block, &value) == LEEL_BLOCK_OK, "append division dividend");
    value = leel_value_int(0);
    check(leel_block_append(block, &value) == LEEL_BLOCK_OK, "append division by zero");
    value = leel_value_primitive_code(6);
    check(leel_block_append(block, &value) == LEEL_BLOCK_OK, "append division instruction");

    value = leel_value_int(73);
    check(leel_vm_push(&vm, &value), "push caller value before execute");
    check(leel_vm_push(&vm, &block_value), "push uncontracted Block reference");
    initial_capacity = vm.capacity;
    check(block->numeric_count > initial_capacity,
          "body pushes more values than the original stack capacity");

    check(!leel_execute_stack_block(&vm, stdout),
          "fail uncontracted execute after its body grows the stack");
    check(vm.size == 2 && vm.values[0].type == LEEL_VALUE_INT
              && vm.values[0].as.integer == 73 && vm.values[1].type == LEEL_VALUE_BLOCK
              && vm.values[1].as.block == block,
          "restore the exact caller stack, including the Block reference");
    check(vm.capacity > initial_capacity,
          "confirm execution grew the stack before rollback");
    check(vm.diagnostic.category == LEEL_ERROR_DIVIDE_BY_ZERO
              && strstr(vm.diagnostic.message, "division by zero") != NULL,
          "preserve the division diagnostic through stack rollback");

    leel_value_clear(&block_value);
    leel_vm_destroy(&vm);
}

static void test_moved_code_keeps_its_original_lexical_binding(void)
{
    LeelVm vm;
    LeelValue source_owner = LEEL_VALUE_INIT;
    LeelValue target_owner = LEEL_VALUE_INIT;
    LeelValue source = LEEL_VALUE_INIT;
    LeelValue value = leel_value_int(11);
    LeelValue code;
    LeelBlockSlotRef source_field;

    leel_vm_init(&vm);
    check(leel_block_create_child(&vm.root, &source_owner) == LEEL_BLOCK_OK,
          "create original lexical owner");
    check(leel_block_create_child(&vm.root, &target_owner) == LEEL_BLOCK_OK,
          "create move destination");
    check(leel_block_define(source_owner.as.block, "x", &value) == LEEL_BLOCK_OK,
          "define the originally bound field");
    value = leel_value_int(22);
    check(leel_block_define(target_owner.as.block, "x", &value) == LEEL_BLOCK_OK,
          "define a same-named field in the destination");
    check(leel_block_create_child(source_owner.as.block, &source) == LEEL_BLOCK_OK,
          "create Code-bearing move source");
    check(leel_block_define(source_owner.as.block, "child", &source) == LEEL_BLOCK_OK,
          "name Code-bearing move source");
    check(leel_block_find_name(source_owner.as.block, "x", &source_field) == LEEL_BLOCK_OK,
          "resolve original field before compiling Code");
    code = leel_value_slot_code(source_field.owner_id, (uint8_t)source_field.kind,
                                source_field.index);
    check(leel_block_append(source.as.block, &code) == LEEL_BLOCK_OK,
          "compile read with its original owner and slot");

    check(leel_block_move(source.as.block, target_owner.as.block) == LEEL_BLOCK_OK,
          "move the Code-bearing child to another owner");
    check(leel_execute_block(&vm, source.as.block, stdout),
          "execute moved Code after adding a same-named destination field");
    check(vm.size == 1 && vm.values[0].type == LEEL_VALUE_INT
              && vm.values[0].as.integer == 11,
          "moved Code still reads the original lexical target");

    leel_value_clear(&source);
    leel_value_clear(&target_owner);
    leel_value_clear(&source_owner);
    leel_vm_destroy(&vm);
}

int main(void)
{
    test_named_input_and_nested_call();
    test_moved_code_keeps_its_original_lexical_binding();
    test_failure_restores_only_input_suffix();
    test_nested_inferred_execute_releases_owner_chain();
    test_failed_uncontracted_execute_rolls_back_after_stack_growth();
    return 0;
}
