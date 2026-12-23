#include "vm.h"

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

static void test_stack_order_and_operations(void)
{
    LeelVm vm;
    LeelValue first = leel_value_int(10);
    LeelValue second = leel_value_int(20);
    LeelValue result = LEEL_VALUE_INIT;

    leel_vm_init(&vm);
    check(leel_vm_push(&vm, &first), "push first");
    check(leel_vm_push(&vm, &second), "push second");
    check(leel_vm_swap(&vm), "swap top values");
    check(leel_vm_pop(&vm, &result) && result.as.integer == 10, "pop swapped top");
    leel_value_clear(&result);
    check(leel_vm_dup(&vm), "duplicate top");
    check(leel_vm_pop(&vm, &result) && result.as.integer == 20, "pop duplicated value");
    leel_value_clear(&result);
    check(leel_vm_drop(&vm), "drop last value");
    check(leel_vm_stack_size(&vm) == 0, "stack empty after drop");
    leel_vm_destroy(&vm);
}

static void test_underflow_preserves_stack_and_position(void)
{
    LeelVm vm;
    LeelValue value = leel_value_int(42);
    LeelValue input = leel_value_int(99);
    LeelValue result = LEEL_VALUE_INIT;
    const LeelDiagnostic *diagnostic;
    size_t previous_base = 0;

    leel_vm_init(&vm);
    check(!leel_vm_pop(&vm, &result), "pop empty stack fails");
    diagnostic = leel_vm_diagnostic(&vm);
    check(diagnostic->category == LEEL_ERROR_STACK_UNDERFLOW, "empty pop category");
    check(leel_vm_push(&vm, &value), "push caller value");
    check(leel_vm_push(&vm, &input), "push frame input");
    leel_vm_set_position(&vm, 7, 3);
    check(leel_vm_enter_frame(&vm, 1, &previous_base), "enter frame with one input");
    check(leel_vm_pop(&vm, &result) && result.as.integer == 99, "frame can pop its input");
    leel_value_clear(&result);
    check(!leel_vm_pop(&vm, &result), "frame cannot pop caller value");
    diagnostic = leel_vm_diagnostic(&vm);
    check(diagnostic->category == LEEL_ERROR_STACK_UNDERFLOW, "frame underflow category");
    check(diagnostic->has_position && diagnostic->line == 7 && diagnostic->column == 3,
          "diagnostic stores source position");
    check(leel_vm_stack_size(&vm) == 1, "failed pop preserves caller stack");
    check(leel_vm_leave_frame(&vm, previous_base), "leave frame");
    check(leel_vm_pop(&vm, &result) && result.as.integer == 42, "caller value remains after frame");
    leel_value_clear(&result);
    leel_vm_destroy(&vm);
}

static void test_failed_output_and_peek_are_non_mutating(void)
{
    LeelVm vm;
    LeelValue value = leel_value_int(8);
    LeelValue occupied = leel_value_int(9);
    LeelValue output = LEEL_VALUE_INIT;

    leel_vm_init(&vm);
    check(leel_vm_push(&vm, &value), "push peek value");
    check(!leel_vm_pop(&vm, &occupied), "pop rejects occupied output");
    check(occupied.type == LEEL_VALUE_INT && occupied.as.integer == 9, "rejected pop preserves output");
    check(leel_vm_stack_size(&vm) == 1, "rejected pop preserves stack");
    check(!leel_vm_peek(&vm, 1, &output), "peek beyond available stack fails");
    check(leel_vm_stack_size(&vm) == 1, "failed peek preserves stack");
    check(leel_vm_peek(&vm, 0, &output) && output.as.integer == 8, "peek copies top value");
    leel_value_clear(&output);
    leel_value_clear(&occupied);
    leel_vm_destroy(&vm);
}

static void test_push_from_stack_across_growth(void)
{
    LeelVm vm;
    LeelValue string = LEEL_VALUE_INIT;
    LeelValue integer = leel_value_int(1);
    LeelValue top = LEEL_VALUE_INIT;
    size_t index;

    leel_vm_init(&vm);
    check(leel_value_string("stable", 6, &string), "construct growth string");
    check(leel_vm_push(&vm, &string), "push growth string");
    for (index = 1; index < 8; index++) {
        check(leel_vm_push(&vm, &integer), "fill initial stack capacity");
    }
    check(leel_vm_push(&vm, &vm.values[0]), "push stack value while growing storage");
    leel_value_clear(&string);
    check(leel_vm_peek(&vm, 0, &top), "peek copied string at top");
    check(top.type == LEEL_VALUE_STRING && leel_value_string_length(&top) == 6
              && memcmp(leel_value_string_bytes(&top), "stable", 6) == 0,
          "push retains aliased string before stack reallocation");
    leel_value_clear(&top);
    leel_vm_destroy(&vm);
}

static void test_immutable_string_lifetime(void)
{
    LeelVm vm;
    LeelValue string = LEEL_VALUE_INIT;
    LeelValue popped = LEEL_VALUE_INIT;
    LeelValue peeked = LEEL_VALUE_INIT;
    static const unsigned char source[] = { 'a', 0, 'b' };
    const unsigned char *bytes;

    leel_vm_init(&vm);
    check(leel_value_string(source, sizeof(source), &string), "construct byte string");
    check(leel_vm_push(&vm, &string), "push string retains it");
    leel_value_clear(&string);
    check(leel_vm_peek(&vm, 0, &peeked), "peek string retains it");
    bytes = leel_value_string_bytes(&peeked);
    check(leel_value_string_length(&peeked) == sizeof(source), "string length is explicit");
    check(bytes != NULL && bytes[0] == 'a' && bytes[1] == 0 && bytes[2] == 'b',
          "embedded zero is preserved");
    leel_value_clear(&peeked);
    check(leel_vm_pop(&vm, &popped), "pop transfers string ownership");
    check(leel_value_string_bytes(&popped)[2] == 'b', "popped string remains alive");
    leel_value_clear(&popped);
    leel_vm_destroy(&vm);
}

static void test_block_and_code_values(void)
{
    LeelVm vm;
    LeelValue block = LEEL_VALUE_INIT;
    LeelValue code = leel_value_primitive_code(5678);
    LeelValue copy = LEEL_VALUE_INIT;

    leel_vm_init(&vm);
    check(leel_block_create_child(&vm.root, &block) == LEEL_BLOCK_OK, "create managed Block value");
    check(leel_value_copy(&block, &copy), "copy Block reference");
    check(copy.type == LEEL_VALUE_BLOCK && copy.as.block == block.as.block, "Block copy aliases same object");
    leel_value_clear(&copy);
    check(leel_vm_push(&vm, &block), "stack retains Block reference");
    leel_value_clear(&block);
    check(vm.root.child_count == 1 && leel_block_is_alive(vm.values[0].as.block),
          "stack hold keeps anonymous Block alive");
    check(leel_vm_drop(&vm), "drop last stack-held Block reference");
    check(vm.root.child_count == 0, "last temporary hold destroys and unlinks anonymous Block");
    check(leel_value_copy(&code, &copy), "copy primitive Code");
    check(copy.type == LEEL_VALUE_CODE && copy.as.code.opcode == LEEL_CODE_PRIMITIVE
          && copy.as.code.operand == UINT64_C(5678), "primitive Code tag/value");
    leel_value_clear(&copy);
    leel_vm_destroy(&vm);
}

int main(void)
{
    test_stack_order_and_operations();
    test_underflow_preserves_stack_and_position();
    test_failed_output_and_peek_are_non_mutating();
    test_push_from_stack_across_growth();
    test_immutable_string_lifetime();
    test_block_and_code_values();
    puts("VM tests passed");
    return EXIT_SUCCESS;
}
