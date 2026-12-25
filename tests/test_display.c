#include "primitives.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void check(bool condition, const char *message)
{
    if (!condition) {
        (void)fprintf(stderr, "FAIL: %s\n", message);
        exit(EXIT_FAILURE);
    }
}

static void check_output(FILE *stream, const char *expected)
{
    char actual[4096];
    size_t length;
    size_t expected_length = strlen(expected);
    check(fflush(stream) == 0 && fseek(stream, 0, SEEK_SET) == 0, "rewind display output");
    length = fread(actual, 1, sizeof(actual), stream);
    check(length == expected_length && memcmp(actual, expected, length) == 0,
          "match deterministic display output exactly");
}

static FILE *open_output(void)
{
    FILE *stream = fopen("display-test-output.tmp", "w+b");
    check(stream != NULL, "open display output fixture");
    return stream;
}

static void close_output(FILE *stream)
{
    fclose(stream);
    check(remove("display-test-output.tmp") == 0, "remove display output fixture");
}

static void test_stack_display_is_frame_local_and_nonmutating(void)
{
    LeelVm vm;
    FILE *stream = open_output();
    size_t previous_base;
    LeelValue prefix = leel_value_int(9);
    LeelValue local = leel_value_int(7);
    LeelValue code = leel_value_primitive_code(0);

    leel_vm_init(&vm);
    check(leel_vm_push(&vm, &prefix) && leel_vm_push(&vm, &local)
              && leel_vm_push(&vm, &code), "push stack display values");
    check(leel_vm_enter_frame(&vm, 2, &previous_base), "enter display frame");
    check(leel_primitive_execute(&vm, ".s", stream), "run .s");
    check_output(stream, "stack: [int 7, Code{PRIMITIVE dup}]\n");
    check(vm.size == 3 && vm.frame_base == 1 && vm.values[0].as.integer == 9
              && vm.values[1].as.integer == 7 && vm.values[2].as.code.operand == 0,
          ".s preserves stack values and observes only the current frame");
    check(leel_vm_leave_frame(&vm, previous_base), "leave display frame");
    close_output(stream);
    leel_vm_destroy(&vm);
}

static void test_words_and_block_see(void)
{
    LeelVm vm;
    LeelValue scalar = leel_value_int(42);
    LeelValue block = LEEL_VALUE_INIT;
    LeelValue code;
    LeelContract contract = LEEL_CONTRACT_INIT;
    FILE *stream;
    char expected[1024];
    uint64_t block_id;

    leel_vm_init(&vm);
    check(leel_block_define(&vm.root, "answer", &scalar) == LEEL_BLOCK_OK,
          "define Root scalar word");
    check(leel_block_create_child(&vm.root, &block) == LEEL_BLOCK_OK,
          "create callable Block for see");
    contract.inputs = (LeelContractInput *)calloc(1, sizeof(*contract.inputs));
    contract.outputs = (LeelValueType *)malloc(sizeof(*contract.outputs));
    check(contract.inputs != NULL && contract.outputs != NULL, "allocate see contract");
    contract.input_count = contract.input_capacity = 1;
    contract.inputs[0].type = LEEL_VALUE_INT;
    contract.output_count = contract.output_capacity = 1;
    contract.outputs[0] = LEEL_VALUE_INT;
    check(leel_block_set_contract(block.as.block, &contract) == LEEL_BLOCK_OK,
          "attach see contract");
    code = leel_value_primitive_code(0);
    check(leel_block_append(block.as.block, &code) == LEEL_BLOCK_OK,
          "append body Code for see");
    check(leel_block_define(&vm.root, "square", &block) == LEEL_BLOCK_OK,
          "define Root callable word");
    block_id = block.as.block->id;

    stream = open_output();
    check(leel_primitive_execute(&vm, "words", stream), "run words");
    (void)snprintf(expected, sizeof(expected),
                   "Words:\n"
                   "  dup: ( T -- T T )\n"
                   "  drop: ( T -- )\n"
                   "  swap: ( T U -- U T )\n"
                   "  +: ( int int -- int )\n"
                   "  -: ( int int -- int )\n"
                   "  *: ( int int -- int )\n"
                   "  /: ( int int -- int )\n"
                   "  print: ( T -- )\n"
                   "  .s: ( -- )\n"
                   "  words: ( -- )\n"
                   "  see: ( Block|Code -- )\n"
                   "  move-block: ( Block Block -- Block )\n"
                   "  new-block: ( Block -- Block )\n"
                   "  initialize-block: ( Block Block -- Block )\n"
                   "  file-read: ( String -- String )\n"
                   "  compile: ( String -- )\n"
                   "  build-block: ( String -- Block )\n"
                   "Root:\n  answer: int 42\n  square: Block#%lu ( int -- int )\n",
                   (unsigned long)block_id);
    check_output(stream, expected);
    check(vm.root.named_count == 2, "words leaves Root catalog unchanged");
    close_output(stream);

    check(leel_vm_push(&vm, &block), "push callable for see");
    stream = open_output();
    check(leel_primitive_execute(&vm, "see", stream), "run see on Block");
    (void)snprintf(expected, sizeof(expected),
                   "Block#%lu\ncontract: ( int -- int )\nfields:\nbody:\n"
                   "  [1] Code{PRIMITIVE dup}\n", (unsigned long)block_id);
    check_output(stream, expected);
    check(vm.size == 0, "see consumes its Block argument after successful output");
    close_output(stream);

    code = leel_value_primitive_reference_code(0);
    check(leel_vm_push(&vm, &code), "push Code for see");
    stream = open_output();
    check(leel_primitive_execute(&vm, "see", stream), "run see on Code");
    check_output(stream, "Code{REF_PRIMITIVE dup}\n");
    check(vm.size == 0, "Code inspection consumes its argument");
    close_output(stream);
    leel_value_clear(&block);
    leel_vm_destroy(&vm);
}

static void test_see_effect_rejects_scalars_without_consuming(void)
{
    LeelVm vm;
    LeelValue integer = leel_value_int(8);
    FILE *stream = open_output();

    leel_vm_init(&vm);
    check(leel_vm_push(&vm, &integer), "push invalid see operand");
    check(!leel_primitive_execute(&vm, "see", stream), "reject scalar see operand");
    check(vm.diagnostic.category == LEEL_ERROR_TYPE && vm.size == 1
              && vm.values[0].as.integer == 8,
          "see type failure preserves the input");
    check_output(stream, "");
    close_output(stream);
    leel_vm_destroy(&vm);
}

int main(void)
{
    test_stack_display_is_frame_local_and_nonmutating();
    test_words_and_block_see();
    test_see_effect_rejects_scalars_without_consuming();
    return EXIT_SUCCESS;
}
