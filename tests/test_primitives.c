#include "primitives.h"

#include <limits.h>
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

static FILE *open_output_file(void)
{
    FILE *stream = fopen("primitive-test-output.tmp", "w+b");

    check(stream != NULL, "open temporary output file");
    return stream;
}

static void push_int(LeelVm *vm, int64_t value)
{
    LeelValue item = leel_value_int(value);
    check(leel_vm_push(vm, &item), "push integer");
}

static void binary_success(const char *name, int64_t left, int64_t right, int64_t expected)
{
    LeelVm vm;
    LeelValue result = LEEL_VALUE_INIT;

    leel_vm_init(&vm);
    push_int(&vm, left);
    push_int(&vm, right);
    check(leel_primitive_execute(&vm, name, NULL), "binary primitive succeeds");
    check(leel_vm_stack_size(&vm) == 1, "binary result replaces both inputs");
    check(leel_vm_pop(&vm, &result) && result.as.integer == expected, "binary result value");
    leel_value_clear(&result);
    leel_vm_destroy(&vm);
}

static void binary_failure(const char *name, int64_t left, int64_t right,
                           LeelErrorCategory category)
{
    LeelVm vm;
    const LeelDiagnostic *diagnostic;

    leel_vm_init(&vm);
    push_int(&vm, left);
    push_int(&vm, right);
    check(!leel_primitive_execute(&vm, name, NULL), "invalid binary primitive fails");
    diagnostic = leel_vm_diagnostic(&vm);
    check(diagnostic->category == category, "binary error category");
    check(leel_vm_stack_size(&vm) == 2, "binary failure preserves stack size");
    check(vm.values[0].type == LEEL_VALUE_INT && vm.values[0].as.integer == left,
          "binary failure preserves left operand");
    check(vm.values[1].type == LEEL_VALUE_INT && vm.values[1].as.integer == right,
          "binary failure preserves right operand");
    leel_vm_destroy(&vm);
}

static void test_table_and_type_effects(void)
{
    size_t count;
    const LeelPrimitive *table = leel_primitive_table(&count);
    LeelVm vm;
    LeelValue string = LEEL_VALUE_INIT;

    check(table != NULL && count == 11, "one table contains eleven primitives");
    check(leel_primitive_find("swap") != NULL
              && leel_primitive_find("swap")->effect.inputs[0] == LEEL_PRIMITIVE_TYPE_T
              && leel_primitive_find("swap")->effect.inputs[1] == LEEL_PRIMITIVE_TYPE_U
              && leel_primitive_find("swap")->effect.outputs[0] == LEEL_PRIMITIVE_TYPE_U,
          "swap effect shares T and U variables");
    leel_vm_init(&vm);
    check(leel_value_string("x", 1, &string), "construct type-check string");
    check(leel_vm_push(&vm, &string) && leel_vm_push(&vm, &string), "push strings");
    check(!leel_primitive_execute(&vm, "+", NULL), "integer primitive rejects strings");
    check(leel_vm_diagnostic(&vm)->category == LEEL_ERROR_TYPE, "type error is reported");
    check(leel_vm_stack_size(&vm) == 2 && vm.values[0].type == LEEL_VALUE_STRING
              && vm.values[1].type == LEEL_VALUE_STRING,
          "type failure preserves input");
    check(!leel_primitive_execute(&vm, "missing", NULL), "unknown primitive fails");
    check(leel_vm_diagnostic(&vm)->category == LEEL_ERROR_UNKNOWN_PRIMITIVE,
          "unknown primitive category");
    leel_value_clear(&string);
    leel_vm_destroy(&vm);
}

static void test_stack_primitives_preserve_block_identity(void)
{
    LeelVm vm;
    LeelValue block = LEEL_VALUE_INIT;

    leel_vm_init(&vm);
    check(leel_block_create_child(&vm.root, &block) == LEEL_BLOCK_OK, "create Block");
    check(leel_vm_push(&vm, &block), "push Block");
    check(leel_primitive_execute(&vm, "dup", NULL), "dup Block");
    check(vm.values[0].as.block == vm.values[1].as.block, "dup preserves Block identity");
    check(leel_primitive_execute(&vm, "drop", NULL), "drop duplicate Block");
    push_int(&vm, 3);
    check(leel_primitive_execute(&vm, "swap", NULL), "swap values");
    check(vm.values[1].type == LEEL_VALUE_BLOCK && vm.values[1].as.block == block.as.block,
          "swap preserves Block identity");
    check(leel_primitive_execute(&vm, "drop", NULL), "drop swapped Block");
    check(leel_vm_stack_size(&vm) == 1, "drop removes only top value");
    leel_value_clear(&block);
    leel_vm_destroy(&vm);
}

static void test_integer_arithmetic(void)
{
    binary_success("+", 2, 3, 5);
    binary_success("+", INT64_MAX, 0, INT64_MAX);
    binary_success("-", INT64_MIN, 0, INT64_MIN);
    binary_success("*", -7, -6, 42);
    binary_success("*", INT64_MAX, 1, INT64_MAX);
    binary_success("/", -7, 3, -2);
    binary_success("/", 7, -3, -2);
    binary_failure("+", INT64_MAX, 1, LEEL_ERROR_INTEGER_OVERFLOW);
    binary_failure("-", INT64_MIN, 1, LEEL_ERROR_INTEGER_OVERFLOW);
    binary_failure("*", INT64_MIN, -1, LEEL_ERROR_INTEGER_OVERFLOW);
    binary_failure("*", INT64_MAX, 2, LEEL_ERROR_INTEGER_OVERFLOW);
    binary_failure("/", 1, 0, LEEL_ERROR_DIVIDE_BY_ZERO);
    binary_failure("/", INT64_MIN, -1, LEEL_ERROR_INTEGER_OVERFLOW);
}

static void expect_print(LeelValue *value, const void *expected, size_t expected_length)
{
    LeelVm vm;
    FILE *stream = open_output_file();
    unsigned char actual[128];
    size_t actual_length;

    check(stream != NULL, "create temporary output");
    leel_vm_init(&vm);
    check(leel_vm_push(&vm, value), "push printable value");
    check(leel_primitive_execute(&vm, "print", stream), "print succeeds");
    check(leel_vm_stack_size(&vm) == 0, "print consumes its input");
    check(fflush(stream) == 0 && fseek(stream, 0, SEEK_SET) == 0, "rewind printed output");
    actual_length = fread(actual, 1, sizeof(actual), stream);
    check(actual_length == expected_length && memcmp(actual, expected, expected_length) == 0,
          "print output bytes");
    leel_vm_destroy(&vm);
    fclose(stream);
    check(remove("primitive-test-output.tmp") == 0, "remove temporary output file");
}

static void test_print_values(void)
{
    static const unsigned char binary_text[] = { 'A', 0, 'B', '\n' };
    LeelValue integer = leel_value_int(-7);
    LeelValue string = LEEL_VALUE_INIT;
    LeelValue code = leel_value_primitive_code(321);
    LeelVm vm;
    LeelValue block = LEEL_VALUE_INIT;

    check(leel_value_string(binary_text, sizeof(binary_text) - 1, &string), "make binary string");
    expect_print(&integer, "-7\n", 3);
    expect_print(&string, binary_text, sizeof(binary_text));
    expect_print(&code, "<Code>\n", 7);

    leel_vm_init(&vm);
    check(leel_block_create_child(&vm.root, &block) == LEEL_BLOCK_OK, "create printable Block");
    expect_print(&block, "<Block>\n", 8);
    leel_value_clear(&block);
    leel_vm_destroy(&vm);
    leel_value_clear(&string);
}

static void test_print_invalidated_block(void)
{
    LeelVm vm;
    LeelValue block = LEEL_VALUE_INIT;
    FILE *stream = open_output_file();
    char actual[32];
    size_t length;

    check(stream != NULL, "create invalid Block output");
    leel_vm_init(&vm);
    check(leel_block_create_child(&vm.root, &block) == LEEL_BLOCK_OK, "create invalidatable Block");
    check(leel_vm_push(&vm, &block), "push Block reference");
    leel_value_clear(&block);
    leel_block_destroy(vm.values[0].as.block);
    check(!leel_block_is_alive(vm.values[0].as.block), "Block is invalidated but retained");
    check(leel_primitive_execute(&vm, "print", stream), "print invalidated Block");
    check(leel_vm_stack_size(&vm) == 0, "invalidated Block print consumes input");
    check(fflush(stream) == 0 && fseek(stream, 0, SEEK_SET) == 0, "rewind invalid Block output");
    length = fread(actual, 1, sizeof(actual), stream);
    check(length == strlen("<Block invalid>\n")
              && memcmp(actual, "<Block invalid>\n", length) == 0,
          "invalid Block renders with a newline");
    leel_vm_destroy(&vm);
    fclose(stream);
    check(remove("primitive-test-output.tmp") == 0, "remove invalid Block output file");
}

int main(void)
{
    test_table_and_type_effects();
    test_stack_primitives_preserve_block_identity();
    test_integer_arithmetic();
    test_print_values();
    test_print_invalidated_block();
    puts("Primitive tests passed");
    return EXIT_SUCCESS;
}
