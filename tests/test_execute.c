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

int main(void)
{
    test_named_input_and_nested_call();
    test_failure_restores_only_input_suffix();
    test_nested_inferred_execute_releases_owner_chain();
    return 0;
}
