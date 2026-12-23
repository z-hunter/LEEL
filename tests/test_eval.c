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

static void test_path_opcodes_keep_stable_targets(void)
{
    static const char source[] =
        "data: { value: 7 ; child: { } ; } ; "
        "reader: { data.value 'data.child 50 -> data.value 'dup } ; 'dup";
    LeelVm vm;
    FILE *output = stdout;
    LeelBlock *data;
    LeelBlock *reader;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, sizeof(source) - 1, output, false) == LEEL_EVAL_OK,
          "compile READ, REF, and WRITE paths");
    check(vm.root.named_count == 2, "publish data and reader Blocks");
    data = vm.root.named[0].value.as.block;
    reader = vm.root.named[1].value.as.block;
    check(reader->numeric_count == 5, "store one literal and four path operations");
    check(reader->numeric[0].type == LEEL_VALUE_CODE
              && reader->numeric[0].as.code.opcode == LEEL_CODE_READ_SLOT,
          "path read lowers to READ_SLOT");
    check(reader->numeric[1].type == LEEL_VALUE_CODE
              && reader->numeric[1].as.code.opcode == LEEL_CODE_REF_SLOT,
          "apostrophe path lowers to REF_SLOT");
    check(reader->numeric[2].type == LEEL_VALUE_INT
              && reader->numeric[2].as.integer == 50,
          "retain an integer literal as data in the body");
    check(reader->numeric[3].type == LEEL_VALUE_CODE
              && reader->numeric[3].as.code.opcode == LEEL_CODE_WRITE_SLOT,
          "path write lowers to WRITE_SLOT");
    check(reader->numeric[0].as.code.operand == data->id
              && reader->numeric[0].as.code.slot_kind == LEEL_BLOCK_SLOT_NAMED
              && reader->numeric[0].as.code.slot_index == 0,
          "READ_SLOT retains the final owner and stable slot");
    check(reader->numeric[1].as.code.operand == data->id
              && reader->numeric[1].as.code.slot_kind == LEEL_BLOCK_SLOT_NAMED
              && reader->numeric[1].as.code.slot_index == 1,
          "REF_SLOT retains the final owner and stable slot");
    check(reader->numeric[3].as.code.operand == data->id
              && reader->numeric[3].as.code.slot_kind == LEEL_BLOCK_SLOT_NAMED
              && reader->numeric[3].as.code.slot_index == 0,
          "WRITE_SLOT retains the final owner and stable slot");
    check(reader->numeric[4].type == LEEL_VALUE_CODE
              && reader->numeric[4].as.code.opcode == LEEL_CODE_REF_PRIMITIVE,
          "compiled apostrophe of a primitive lowers to REF_PRIMITIVE");
    check(leel_vm_stack_size(&vm) == 1 && vm.values[0].type == LEEL_VALUE_CODE
              && vm.values[0].as.code.opcode == LEEL_CODE_PRIMITIVE,
          "top-level apostrophe of a primitive returns Code without executing it");
    check(reader->numeric_code_sealed, "compiled path code is immutable");
    leel_vm_destroy(&vm);
}

static void test_contract_validation_and_local_input(void)
{
    static const char source[] =
        "inc: ( int -- int ) { 1 + } ; "
        "scale: ( int factor:int -- int ) { factor * } ; "
        "caller: ( int -- int ) { inc } ;";
    LeelVm vm;
    LeelBlock *inc;
    LeelBlock *scale;
    LeelBlock *caller;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, sizeof(source) - 1, stdout, false) == LEEL_EVAL_OK,
          "validate and publish mixed and calling contracts");
    check(vm.root.named_count == 3, "publish each validated contract Block");
    inc = vm.root.named[0].value.as.block;
    scale = vm.root.named[1].value.as.block;
    caller = vm.root.named[2].value.as.block;
    check(inc->has_contract && inc->contract.input_count == 1
              && inc->contract.outputs[0] == LEEL_VALUE_INT,
          "store the validated input/output shape on the Block");
    check(scale->numeric_count == 2
              && scale->numeric[0].type == LEEL_VALUE_CODE
              && scale->numeric[0].as.code.opcode == LEEL_CODE_READ_LOCAL
              && scale->numeric[0].as.code.operand == 1,
          "named input lowers to READ_LOCAL at its contract ordinal");
    check(caller->numeric_count == 1 && caller->numeric[0].type == LEEL_VALUE_CODE
              && caller->numeric[0].as.code.opcode == LEEL_CODE_CALL_SLOT
              && caller->numeric[0].as.code.operand == vm.root.id
              && caller->numeric[0].as.code.slot_index == 0,
          "unqualified contracted name lowers to CALL_SLOT");
    check(inc->numeric_code_sealed && scale->numeric_code_sealed,
          "contracted code bodies remain immutable");
    leel_vm_destroy(&vm);
}

static void test_no_nested_named_input_capture(void)
{
    static const char source[] = "bad: ( n:int -- int ) { child: { n } ; 1 } ;";
    LeelVm vm;
    const LeelDiagnostic *diagnostic;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, sizeof(source) - 1, stdout, false) == LEEL_EVAL_ERROR,
          "reject a nested Block that captures a contract input");
    diagnostic = leel_vm_diagnostic(&vm);
    check(diagnostic != NULL && diagnostic->message != NULL
              && strstr(diagnostic->message, "cannot capture") != NULL,
          "report named input capture rejection");
    check(vm.root.named_count == 0, "keep failed contract unpublished");
    leel_vm_destroy(&vm);
}

static void test_qualified_contract_path_is_a_read(void)
{
    static const char source[] =
        "box: { inc: ( int -- int ) { 1 + } ; } ; "
        "reader: { box.inc } ; box.inc";
    LeelVm vm;
    LeelBlock *box;
    LeelBlock *reader;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, sizeof(source) - 1, stdout, false) == LEEL_EVAL_OK,
          "read a contracted word through a qualified path");
    check(vm.root.named_count == 2, "publish the data and reader Blocks");
    box = vm.root.named[0].value.as.block;
    reader = vm.root.named[1].value.as.block;
    check(box->named_count == 1 && box->named[0].value.type == LEEL_VALUE_BLOCK
              && box->named[0].value.as.block->has_contract,
          "nested callable remains a contracted Block value");
    check(reader->numeric_count == 1 && reader->numeric[0].type == LEEL_VALUE_CODE
              && reader->numeric[0].as.code.opcode == LEEL_CODE_READ_SLOT,
          "qualified contracted path lowers to READ_SLOT");
    check(leel_vm_stack_size(&vm) == 1 && vm.values[0].type == LEEL_VALUE_BLOCK
              && vm.values[0].as.block->has_contract,
          "top-level qualified path returns the Block without calling it");
    leel_vm_destroy(&vm);
}

static void test_unqualified_call_executes(void)
{
    static const char source[] = "identity: ( int -- int ) { } ; 5 identity";
    LeelVm vm;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, sizeof(source) - 1, stdout, false) == LEEL_EVAL_OK,
          "execute a top-level unqualified contracted word");
    check(vm.root.named_count == 1 && vm.root.named[0].value.as.block->has_contract
              && leel_vm_stack_size(&vm) == 1 && vm.values[0].as.integer == 5,
          "replace inputs with outputs instead of pushing the callable as data");
    leel_vm_destroy(&vm);
}

static void test_zero_input_effect_keeps_block_identity(void)
{
    static const char source[] = "holder: { { 9 } } ;";
    LeelVm vm;
    LeelBlock *holder;
    LeelBlock *child;
    LeelAbstractEffect effect = {0};

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, sizeof(source) - 1, stdout, false) == LEEL_EVAL_OK,
          "build a data Block with a nested Block value");
    holder = vm.root.named[0].value.as.block;
    child = holder->numeric[0].as.block;
    check(leel_contract_infer_block_effect(&vm, holder, &effect),
          "infer a zero-input effect through the shared validator");
    check(effect.count == 1 && effect.values[0].type == LEEL_VALUE_BLOCK
              && effect.values[0].known_block_id == child->id,
          "inferred Block output retains known identity");
    leel_contract_abstract_effect_clear(&effect);
    leel_vm_destroy(&vm);
}

int main(void)
{
    test_path_opcodes_keep_stable_targets();
    test_contract_validation_and_local_input();
    test_no_nested_named_input_capture();
    test_qualified_contract_path_is_a_read();
    test_unqualified_call_executes();
    test_zero_input_effect_keeps_block_identity();
    return 0;
}
