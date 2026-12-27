#include "eval.h"
#include "execute.h"
#include "primitives.h"
#include "display.h"
#include "block.h"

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

static void test_qualified_contract_path_calls_words(void)
{
    static const char source[] =
        "box: { inc: ( int -- int ) { 1 + } ; } ; "
        "reader: ( int -- int ) { box.inc } ; answer: 5 box.inc ; 5 box.inc answer";
    LeelVm vm;
    LeelBlock *box;
    LeelBlock *reader;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, sizeof(source) - 1, stdout, false) == LEEL_EVAL_OK,
          "call a contracted word through a qualified path");
    check(vm.root.named_count == 3, "publish the data, reader, and RHS result");
    box = vm.root.named[0].value.as.block;
    reader = vm.root.named[1].value.as.block;
    check(box->named_count == 1 && box->named[0].value.type == LEEL_VALUE_BLOCK
              && box->named[0].value.as.block->has_contract,
          "nested callable remains a contracted Block value");
    check(reader->numeric_count == 1 && reader->numeric[0].type == LEEL_VALUE_CODE
              && reader->numeric[0].as.code.opcode == LEEL_CODE_CALL_METHOD,
          "qualified contracted path compiles to a call");
    check(leel_vm_stack_size(&vm) == 2 && vm.values[0].type == LEEL_VALUE_INT
              && vm.values[0].as.integer == 6 && vm.values[1].type == LEEL_VALUE_INT
              && vm.values[1].as.integer == 6,
          "qualified calls work directly and inside an eagerly evaluated RHS");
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

static void test_uncontracted_block_is_called_by_name(void)
{
    static const char source[] = "inc: { 1 + } ; 5 inc";
    LeelVm vm;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, sizeof(source) - 1, stdout, false) == LEEL_EVAL_OK,
          "call an uncontracted Block by its dictionary name");
    check(leel_vm_stack_size(&vm) == 1 && vm.values[0].type == LEEL_VALUE_INT
              && vm.values[0].as.integer == 6,
          "uncontracted call consumes and returns its stack effect");
    leel_vm_destroy(&vm);
}

static void test_block_argument_is_a_reference_until_execute(void)
{
    static const char source[] = "run: ( body:Block -- Block ) { body } ; { 7 } run execute";
    LeelVm vm;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, sizeof(source) - 1, stdout, false) == LEEL_EVAL_OK,
          "pass a Block argument through a contracted word");
    check(leel_vm_stack_size(&vm) == 1 && vm.values[0].type == LEEL_VALUE_INT
              && vm.values[0].as.integer == 7,
          "reading the named Block input returns its reference and execute runs it");
    leel_vm_destroy(&vm);
}

static void test_dynamic_block_reads_named_and_numeric(void)
{
    static const char source[] =
        "read-name: (b:Block -- ) { b.x print } ; "
        "read-index: (b:Block -- ) { b[1] print } ; "
        "read-string: (b:Block -- ) { b.label print } ; "
        "{ y: 7 ; x: 41 ; } read-name { 73 } read-index "
        "{ x: 52 ; y: 8 ; } read-name { 89 } read-index "
        "{ label: \"hello\" ; } read-string";
    LeelVm vm;
    FILE *output = tmpfile();
    static const char expected[] = "41\n73\n52\n89\nhello\n";
    char printed[sizeof(expected)] = {0};

    check(output != NULL, "open temporary output for dynamic Block reads");
    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, sizeof(source) - 1, output, false) == LEEL_EVAL_OK,
          "read named and numeric fields from each Block argument");
    rewind(output);
    check(fread(printed, 1, sizeof(expected) - 1, output) == sizeof(expected) - 1
              && memcmp(printed, expected, sizeof(expected) - 1) == 0,
          "dynamic reads select the supplied instance's field without changing its value");
    check(leel_vm_stack_size(&vm) == 0, "print consumes each dynamically read value");
    leel_vm_destroy(&vm);
    fclose(output);
}

static void test_dynamic_block_read_failures_restore_call_frame(void)
{
    static const char missing[] =
        "read: (b:Block -- ) { b.x drop } ; { y: 1 ; } read";
    static const char wrong_type[] = "read: (b:Block -- ) { b.x drop } ; 10 read";
    static const char missing_index[] = "read: (b:Block -- ) { b[2] drop } ; { 1 } read";
    static const char call[] = "read";
    LeelVm vm;
    LeelBlock invalid;
    LeelValue value = LEEL_VALUE_INIT;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, missing, sizeof(missing) - 1, stdout, false) == LEEL_EVAL_ERROR,
          "report a missing dynamic named field");
    check(vm.size == 1 && vm.values[0].type == LEEL_VALUE_BLOCK,
          "missing-field failure restores the caller's Block argument");
    leel_vm_destroy(&vm);

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, wrong_type, sizeof(wrong_type) - 1, stdout, false) == LEEL_EVAL_ERROR,
          "reject a non-Block value passed to a Block input");
    check(vm.size == 1 && vm.values[0].type == LEEL_VALUE_INT
              && vm.values[0].as.integer == 10,
          "input-type failure restores the caller's original stack value");
    leel_vm_destroy(&vm);

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, missing_index, sizeof(missing_index) - 1, stdout, false)
              == LEEL_EVAL_ERROR,
          "report an out-of-range dynamic numeric field");
    check(vm.size == 1 && vm.values[0].type == LEEL_VALUE_BLOCK,
          "out-of-range failure restores the caller's Block argument");
    leel_vm_destroy(&vm);

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, "read: (b:Block -- ) { b.x drop } ;",
                         sizeof("read: (b:Block -- ) { b.x drop } ;") - 1,
                         stdout, false) == LEEL_EVAL_OK,
          "define an accessor before invalidating its input Block");
    check(leel_block_init(&invalid, 0) == LEEL_BLOCK_OK,
          "initialize an independently owned Block handle");
    value.type = LEEL_VALUE_BLOCK;
    value.as.block = &invalid;
    check(leel_vm_push(&vm, &value), "push the live Block handle as an argument");
    leel_block_destroy(&invalid);
    check(leel_eval_unit(&vm, call, sizeof(call) - 1, stdout, false) == LEEL_EVAL_ERROR,
          "reject access through an invalidated Block handle");
    check(vm.size == 1 && vm.values[0].type == LEEL_VALUE_BLOCK
              && !leel_block_is_alive(vm.values[0].as.block),
          "invalid-handle failure restores the original stack value");
    leel_vm_destroy(&vm);
}

static void test_dynamic_block_read_is_inert_and_cloneable(void)
{
    static const char source[] =
        "read: (b:Block -- ) { b.x drop } ; "
        "copy: (word:Block -- Block) { word new-block } ; "
        "{ x: { 99 } ; } dup 'read copy execute read";
    LeelVm vm;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, sizeof(source) - 1, stdout, false) == LEEL_EVAL_OK,
          "use a cloned accessor and read a Block-valued field");
    check(leel_vm_stack_size(&vm) == 0,
          "reading and dropping a Block-valued field never executes that field");
    leel_vm_destroy(&vm);
}

static void test_dynamic_block_read_rejects_unproven_typed_use(void)
{
    static const char typed[] = "bad: (b:Block -- int) { b.x 1 + } ;";
    static const char quoted[] = "bad: (b:Block -- ) { 'b.x drop } ;";
    LeelVm vm;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, typed, sizeof(typed) - 1, stdout, false) == LEEL_EVAL_ERROR,
          "reject arithmetic on a dynamically typed field");
    check(vm.root.named_count == 0, "do not publish a word with an unproven typed operation");
    leel_vm_destroy(&vm);

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, quoted, sizeof(quoted) - 1, stdout, false) == LEEL_EVAL_ERROR,
          "reject apostrophe references through a dynamic Block argument");
    leel_vm_destroy(&vm);
}

static void test_dynamic_block_read_uses_local_shadow_and_owned_key(void)
{
    static const char prefix[] = "b: { x: 1 ; } ; ";
    static const char suffix[] = " read: (b:Block -- ) { b.x print } ;";
    size_t length = sizeof(prefix) - 1 + sizeof(suffix) - 1;
    char *source = (char *)malloc(length);
    FILE *output = tmpfile();
    LeelVm vm;
    LeelBlock *reader;
    char printed[1] = {0};

    check(source != NULL && output != NULL, "allocate source and output for dynamic-key lifetime");
    memcpy(source, prefix, sizeof(prefix) - 1);
    memcpy(source + sizeof(prefix) - 1, suffix, sizeof(suffix) - 1);
    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, length, output, false) == LEEL_EVAL_OK,
          "allow a named Block input to shadow a same-named Root value");
    memset(source, '!', length);
    free(source);
    reader = vm.root.named[1].value.as.block;
    check(reader->numeric_count == 2 && reader->numeric[0].type == LEEL_VALUE_CODE
              && reader->numeric[0].as.code.opcode == LEEL_CODE_READ_LOCAL_FIELD,
          "compile dynamic named access as a distinct local-field instruction");
    check(leel_eval_unit(&vm, "{ x: 2 ; } read", sizeof("{ x: 2 ; } read") - 1,
                         output, false) == LEEL_EVAL_OK,
          "execute a dynamic read after the original source buffer has been released");
    rewind(output);
    check(fread(printed, 1, sizeof(printed), output) == sizeof(printed) && printed[0] == '2',
          "resolve a shadowing local against the passed Block after source storage is gone");
    check(leel_display_see(output, &vm, &vm.root.named[1].value),
          "display compiled dynamic access after its source buffer is gone");
    rewind(output);
    {
        char display[512] = {0};
        size_t count = fread(display, 1, sizeof(display) - 1, output);
        check(count > 0 && strstr(display, "x") != NULL,
              "introspection retains the dynamic field key independently of source text");
    }
    leel_vm_destroy(&vm);
    fclose(output);
}

static void test_qualified_uncontracted_name_calls_and_quote_references(void)
{
    static const char source[] =
        "A: { child: { 9 } ; } ; caller: ( -- int ) { A.child } ; "
        "A.child caller 'A.child execute";
    LeelVm vm;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, sizeof(source) - 1, stdout, false) == LEEL_EVAL_OK,
          "call qualified uncontracted Blocks directly and through compiled Code");
    check(vm.size == 3 && vm.values[0].type == LEEL_VALUE_INT
              && vm.values[0].as.integer == 9 && vm.values[1].as.integer == 9
              && vm.values[2].type == LEEL_VALUE_INT && vm.values[2].as.integer == 9,
          "apostrophe returns the qualified Block reference and execute calls that object");
    leel_vm_destroy(&vm);
}

static void test_redefinition_replaces_user_word(void)
{
    static const char first[] =
        "answer: ( -- int ) { 1 } ; caller: ( -- int ) { answer } ; 'answer";
    static const char second[] = "answer: ( -- int ) { 2 } ;";
    static const char invoke[] = "execute caller answer";
    LeelVm vm;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, first, sizeof(first) - 1, stdout, false) == LEEL_EVAL_OK,
          "define the first version of a user word");
    check(leel_vm_stack_size(&vm) == 1 && vm.values[0].type == LEEL_VALUE_BLOCK,
          "retain a reference to the first definition");
    check(leel_eval_unit(&vm, second, sizeof(second) - 1, stdout, false) == LEEL_EVAL_OK,
          "replace a user word in the same dictionary");
    check(leel_eval_unit(&vm, invoke, sizeof(invoke) - 1, stdout, false) == LEEL_EVAL_OK,
          "execute a pre-redefinition reference, old caller, and new direct name");
    check(vm.size == 3 && vm.values[0].type == LEEL_VALUE_INT
              && vm.values[0].as.integer == 1 && vm.values[1].as.integer == 1
              && vm.values[2].as.integer == 2,
          "compiled caller keeps the old definition while a direct call sees the replacement");
    leel_vm_destroy(&vm);
}

static void test_redefinition_of_primitive_is_rejected(void)
{
    static const char source[] = "dup: { 1 } ;";
    LeelVm vm;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, sizeof(source) - 1, stdout, false) == LEEL_EVAL_ERROR,
          "reject redefining a built-in primitive");
    check(vm.root.named_count == 0, "leave Root unchanged after primitive redefinition fails");
    leel_vm_destroy(&vm);
}

static void test_failed_redefinition_keeps_old_definition(void)
{
    static const char first[] = "answer: ( -- int ) { 1 } ;";
    static const char failed[] = "answer: 1 2 ;";
    static const char call[] = "answer";
    LeelVm vm;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, first, sizeof(first) - 1, stdout, false) == LEEL_EVAL_OK,
          "define the original word before a failed replacement");
    check(leel_eval_unit(&vm, failed, sizeof(failed) - 1, stdout, false) == LEEL_EVAL_ERROR,
          "reject a replacement whose right-hand side leaves two values");
    check(leel_eval_unit(&vm, call, sizeof(call) - 1, stdout, false) == LEEL_EVAL_OK,
          "call the old definition after replacement failure");
    check(leel_vm_stack_size(&vm) == 1 && vm.values[0].type == LEEL_VALUE_INT
              && vm.values[0].as.integer == 1,
          "failed replacement leaves the previous implementation callable");
    leel_vm_destroy(&vm);
}

static void test_failed_rhs_preserves_caller_stack(void)
{
    static const char source[] = "41 answer: 1 2 ;";
    LeelVm vm;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, sizeof(source) - 1, stdout, false) == LEEL_EVAL_ERROR,
          "reject a definition whose right-hand side leaves multiple values");
    check(vm.root.named_count == 0 && leel_vm_stack_size(&vm) == 1
              && vm.values[0].type == LEEL_VALUE_INT && vm.values[0].as.integer == 41,
          "failed RHS neither publishes its name nor consumes the caller stack prefix");
    leel_vm_destroy(&vm);
}

static void test_contract_can_use_proven_uncontracted_effect(void)
{
    static const char source[] = "step: { 1 + } ; checked: ( int -- int ) { step } ; 5 checked";
    LeelVm vm;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, sizeof(source) - 1, stdout, false) == LEEL_EVAL_OK,
          "accept a contract call whose uncontracted effect can be inferred");
    check(leel_vm_stack_size(&vm) == 1 && vm.values[0].type == LEEL_VALUE_INT
              && vm.values[0].as.integer == 6,
          "compose the inferred effect into the caller contract");
    leel_vm_destroy(&vm);
}

static void test_uncontracted_call_failure_restores_input_frame(void)
{
    static const char source[] =
        "fail: { drop 1 0 / } ; caller: ( int -- int ) { fail } ; 99 caller";
    LeelVm vm;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, sizeof(source) - 1, stdout, false) == LEEL_EVAL_ERROR,
          "report a runtime error from an uncontracted call");
    check(leel_vm_stack_size(&vm) == 1 && vm.values[0].type == LEEL_VALUE_INT
              && vm.values[0].as.integer == 99,
          "failed uncontracted call restores its caller frame");
    leel_vm_destroy(&vm);
}

static void test_failed_copy_rhs_releases_temporary_clone(void)
{
    static const char prototype[] = "prototype: { inner: { value: 7 ; } ; } ;";
    static const char failed[] = "failed: 'prototype block.new 1 ;";
    LeelVm vm;
    size_t original_children;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, prototype, sizeof(prototype) - 1, stdout, false) == LEEL_EVAL_OK,
          "define a prototype before failed copy publication");
    original_children = vm.root.child_count;
    check(leel_eval_unit(&vm, failed, sizeof(failed) - 1, stdout, false) == LEEL_EVAL_ERROR,
          "reject an RHS that leaves the cloned Block and an extra value");
    check(vm.root.named_count == 1 && vm.root.child_count == original_children,
          "failed RHS removes the temporary clone and leaves the prototype published");
    leel_vm_destroy(&vm);
}

static void test_failed_nested_method_restores_self_and_stack(void)
{
    static const char source[] =
        "receiver: { x: 2 ; fail: { self.x 1 0 / } ; } ; "
        "outer: { x: 1 ; run: { receiver.fail self.x print } ; } ; outer.run";
    LeelVm vm;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, sizeof(source) - 1, stdout, false) == LEEL_EVAL_ERROR,
          "propagate failure from a nested method");
    check(vm.current_self == NULL, "failed nested method restores the previous self context");
    leel_vm_destroy(&vm);
}

static void test_failed_implicit_move_restores_direct_and_compiled_calls(void)
{
    static const char setup[] =
        "block: { move: ( Block Block -- Block ) { move-block } ; } ; "
        "A: { child: { } ; } ; B: { child: { } ; } ; "
        "run: ( Block -- Block ) { A.child.move } ;";
    static const char direct[] = "'B A.child.move";
    static const char compiled[] = "'B run";
    LeelVm vm;
    LeelBlock *target;
    LeelBlockSlotRef slot;
    LeelValue root_target = LEEL_VALUE_INIT;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, setup, sizeof(setup) - 1, stdout, false) == LEEL_EVAL_OK,
          "prepare colliding names for implicit standard move");
    check(leel_eval_unit(&vm, direct, sizeof(direct) - 1, stdout, false) == LEEL_EVAL_ERROR,
          "reject direct implicit move with a target name collision");
    check(vm.current_self == NULL && leel_vm_stack_size(&vm) == 1
              && vm.values[0].type == LEEL_VALUE_BLOCK,
          "direct implicit failure restores self and target argument");
    target = vm.values[0].as.block;
    check(leel_block_find_name(&vm.root, "B", &slot) == LEEL_BLOCK_OK
              && leel_block_read(&vm.root, slot, &root_target) == LEEL_BLOCK_OK
              && root_target.as.block == target,
          "direct implicit failure preserves the original target reference");
    leel_value_clear(&root_target);
    check(leel_eval_unit(&vm, compiled, sizeof(compiled) - 1, stdout, false) == LEEL_EVAL_ERROR,
          "reject compiled implicit move with a target name collision");
    check(vm.current_self == NULL && leel_vm_stack_size(&vm) == 2
              && vm.values[0].as.block == target && vm.values[1].as.block == target,
          "compiled implicit failure restores self and the contract argument");
    leel_vm_destroy(&vm);
}

static void test_compile_and_import_source_boundaries(void)
{
    static const char initial[] =
        "box: { x: 1 ; } ; stable: ( -- int ) { 1 } ; "
        "caller: ( -- int ) { stable } ; set_box: ( -- int ) { 3 -> box.x 3 print 4 } ;";
    static const char failed_compile[] =
        "added: 2 ; stable: ( -- int ) { 8 } ; bad: set_box set_box ;";
    static const char successful_redefinition[] = "stable: stable 5 + ;";
    static const char call_versions[] = "caller stable";
    static const char plain_code[] = "2 3 +";
    static const char protected_name[] = "dup: { } ;";
    static const char module_source[] = "inner: { 9 } ; 7 print";
    static const char malformed_module[] = "inner: { 9 } ;\n\"unterminated";
    static const char bad_first_line[] = "unknown";
    static const char unmatched_close[] = "inner: { 9 } ;\n}";
    LeelVm vm;
    LeelBlockSlotRef slot;
    LeelValue value = LEEL_VALUE_INIT;
    FILE *output = tmpfile();
    char printed[16] = {0};
    long before_import;

    check(output != NULL, "create compile/import output capture");
    leel_vm_init(&vm);
    check(leel_compile_source(&vm, initial, sizeof(initial) - 1, output) == LEEL_EVAL_OK,
          "compile initial Root declaration");
    check(leel_compile_source(&vm, failed_compile, sizeof(failed_compile) - 1, output)
              == LEEL_EVAL_ERROR,
          "roll back all names after a later declaration fails");
    check(leel_block_find_name(&vm.root, "added", &slot) == LEEL_BLOCK_NOT_FOUND
              && leel_block_find_name(&vm.root, "bad", &slot) == LEEL_BLOCK_NOT_FOUND
              && leel_block_find_name(&vm.root, "stable", &slot) == LEEL_BLOCK_OK
              && leel_block_read(&vm.root, slot, &value) == LEEL_BLOCK_OK
              && value.type == LEEL_VALUE_BLOCK,
          "failed compile removes new names and restores overwritten bindings");
    leel_value_clear(&value);
    check(leel_block_find_name(&vm.root, "box", &slot) == LEEL_BLOCK_OK
              && leel_block_read(&vm.root, slot, &value) == LEEL_BLOCK_OK,
          "read external object after failed compile");
    {
        LeelBlockSlotRef field;
        LeelValue written = LEEL_VALUE_INIT;
        check(leel_block_find_name(value.as.block, "x", &field) == LEEL_BLOCK_OK
                  && leel_block_read(value.as.block, field, &written) == LEEL_BLOCK_OK
                  && written.type == LEEL_VALUE_INT && written.as.integer == 3,
              "RHS write to an existing object survives compile rollback");
        leel_value_clear(&written);
    }
    leel_value_clear(&value);
    before_import = ftell(output);
    check(before_import == 4, "RHS output survives compile rollback");
    check(leel_compile_source(&vm, plain_code, sizeof(plain_code) - 1, output)
              == LEEL_EVAL_ERROR,
          "compile rejects unbound top-level instructions");
    check(leel_compile_source(&vm, protected_name, sizeof(protected_name) - 1, output)
              == LEEL_EVAL_ERROR,
          "compile refuses to replace a protected primitive");
    check(leel_compile_source(&vm, successful_redefinition,
                              sizeof(successful_redefinition) - 1, output) == LEEL_EVAL_OK,
          "compile successfully replaces an ordinary Root definition");
    check(leel_eval_unit(&vm, call_versions, sizeof(call_versions) - 1, output, false)
              == LEEL_EVAL_OK
              && vm.size == 2 && vm.values[0].as.integer == 1 && vm.values[1].as.integer == 6,
          "old compiled binding remains stable while direct lookup sees the new version");
    while (vm.size != 0) check(leel_vm_drop(&vm), "clear compile version test stack");
    check(leel_import_source(&vm, module_source, sizeof(module_source) - 1,
                             output, &value) == LEEL_EVAL_OK,
          "import builds a private module Block");
    check(leel_block_find_name(&vm.root, "inner", &slot) == LEEL_BLOCK_NOT_FOUND
              && leel_block_find_name(value.as.block, "inner", &slot) == LEEL_BLOCK_OK,
          "import keeps module definitions out of Root");
    check(ftell(output) == before_import, "import does not execute the module body");
    check(leel_execute_block(&vm, value.as.block, output),
          "execute imported module body explicitly");
    check(leel_execute_block(&vm, value.as.block, output),
          "execute imported module body again");
    rewind(output);
    check(fread(printed, 1, sizeof(printed) - 1, output) == 8
              && strcmp(printed, "3\n3\n7\n7\n") == 0,
          "repeated module calls execute body without rebuilding definitions");
    check(leel_block_find_name(value.as.block, "inner", &slot) == LEEL_BLOCK_OK,
          "module child remains present after repeated calls");
    leel_value_clear(&value);
    check(leel_import_source(&vm, "", 0, output, &value) == LEEL_EVAL_OK
              && value.type == LEEL_VALUE_BLOCK && value.as.block->numeric_count == 0,
          "empty source imports as an empty Block");
    leel_value_clear(&value);
    check(leel_import_source(&vm, malformed_module, sizeof(malformed_module) - 1,
                             output, &value) != LEEL_EVAL_OK
              && value.type == LEEL_VALUE_NONE,
          "malformed import does not publish or return a partial module");
    check(vm.diagnostic.line == 2, "import diagnostics retain source line numbers");
    check(leel_import_source(&vm, bad_first_line, sizeof(bad_first_line) - 1,
                             output, &value) != LEEL_EVAL_OK
              && vm.diagnostic.line == 1 && vm.diagnostic.column == 1,
          "import diagnostics report a bad first-line token at its source position");
    check(leel_import_source(&vm, unmatched_close, sizeof(unmatched_close) - 1,
                             output, &value) != LEEL_EVAL_OK
              && vm.diagnostic.line == 2,
          "import diagnostics report an unmatched source brace");
    vm.loader_depth = 64;
    check(leel_compile_source(&vm, initial, sizeof(initial) - 1, output) == LEEL_EVAL_ERROR
              && vm.loader_depth == 64,
          "source-loading recursion limit rejects nested compile without changing depth");
    vm.loader_depth = 0;
    leel_vm_destroy(&vm);
    fclose(output);
}

static void test_file_read_returns_source_without_execution(void)
{
    static const char source[] = "delayed: { 7 print } ; delayed";
    static const char path[] = "leel-file-read-test.tmp";
    static const char missing_path[] = "leel-file-read-missing.tmp";
    static const char malformed_source[] = "}";
    static const char import_word[] = "import: ( String -- Block ) { file-read build-block } ;";
    static const char failed_import[] = "\"leel-file-read-missing.tmp\" import";
    LeelVm vm;
    LeelValue value = LEEL_VALUE_INIT;
    LeelBlockSlotRef slot;
    FILE *file = fopen(path, "wb");
    FILE *output = tmpfile();
    check(file != NULL && output != NULL, "create file-read test resources");
    check(fwrite(source, 1, sizeof(source) - 1, file) == sizeof(source) - 1,
          "write file-read fixture source");
    check(fclose(file) == 0, "close file-read fixture source");
    leel_vm_init(&vm);
    check(leel_value_string(path, sizeof(path) - 1, &value) && leel_vm_push(&vm, &value),
          "push file-read path");
    leel_value_clear(&value);
    check(leel_primitive_execute(&vm, "file-read", output),
          "read a source file as a String");
    check(vm.size == 1 && vm.values[0].type == LEEL_VALUE_STRING
              && leel_value_string_length(&vm.values[0]) == sizeof(source) - 1
              && memcmp(leel_value_string_bytes(&vm.values[0]), source, sizeof(source) - 1) == 0,
          "file-read returns the exact source text");
    check(ftell(output) == 0 && leel_block_find_name(&vm.root, "delayed", &slot)
              == LEEL_BLOCK_NOT_FOUND,
          "file-read neither prints nor publishes source definitions");
    leel_value_clear(&vm.values[0]);
    vm.size = 0;
    check(leel_value_string(path, sizeof(path) - 1, &value) && leel_vm_push(&vm, &value),
          "push source path for LEEL import steps");
    leel_value_clear(&value);
    check(leel_primitive_execute(&vm, "file-read", output)
              && leel_primitive_execute(&vm, "build-block", output)
              && vm.size == 1 && vm.values[0].type == LEEL_VALUE_BLOCK,
          "file-read and build-block return a separate module Block");
    check(ftell(output) == 0 && leel_block_find_name(&vm.root, "delayed", &slot)
              == LEEL_BLOCK_NOT_FOUND,
          "building a module leaves its definitions private and defers the body");
    check(leel_execute_block(&vm, vm.values[0].as.block, output),
          "execute an imported file body explicitly");
    check(ftell(output) == 2, "imported file body runs only when called");
    leel_value_clear(&vm.values[0]);
    vm.size = 0;
    check(leel_compile_source(&vm, import_word, sizeof(import_word) - 1, output)
              == LEEL_EVAL_OK,
          "compile import as a LEEL word using the String alias");
    check(leel_eval_unit(&vm, failed_import, sizeof(failed_import) - 1, output, false)
              == LEEL_EVAL_ERROR
              && vm.size == 1 && vm.values[0].type == LEEL_VALUE_STRING
              && leel_value_string_length(&vm.values[0]) == sizeof(missing_path) - 1,
          "failed LEEL import preserves its path input");
    leel_value_clear(&vm.values[0]);
    vm.size = 0;
    check(leel_value_string(missing_path, sizeof(missing_path) - 1, &value)
              && leel_vm_push(&vm, &value),
          "push a missing file path");
    leel_value_clear(&value);
    check(!leel_primitive_execute(&vm, "file-read", output)
              && vm.size == 1 && vm.values[0].type == LEEL_VALUE_STRING
              && leel_value_string_length(&vm.values[0]) == sizeof(missing_path) - 1,
          "failed file-read preserves its path operand");
    leel_value_clear(&vm.values[0]);
    vm.size = 0;
    check(leel_value_string(malformed_source, sizeof(malformed_source) - 1, &value)
              && leel_vm_push(&vm, &value),
          "push malformed source for build-block");
    leel_value_clear(&value);
    check(!leel_primitive_execute(&vm, "build-block", output)
              && vm.size == 1 && vm.values[0].type == LEEL_VALUE_STRING
              && leel_value_string_length(&vm.values[0]) == sizeof(malformed_source) - 1,
          "failed build-block preserves its source operand");
    leel_vm_destroy(&vm);
    fclose(output);
    check(remove(path) == 0, "remove file-read fixture source");
}

int main(void)
{
    test_path_opcodes_keep_stable_targets();
    test_contract_validation_and_local_input();
    test_no_nested_named_input_capture();
    test_qualified_contract_path_calls_words();
    test_unqualified_call_executes();
    test_zero_input_effect_keeps_block_identity();
    test_uncontracted_block_is_called_by_name();
    test_block_argument_is_a_reference_until_execute();
    test_dynamic_block_reads_named_and_numeric();
    test_dynamic_block_read_failures_restore_call_frame();
    test_dynamic_block_read_is_inert_and_cloneable();
    test_dynamic_block_read_rejects_unproven_typed_use();
    test_dynamic_block_read_uses_local_shadow_and_owned_key();
    test_qualified_uncontracted_name_calls_and_quote_references();
    test_redefinition_replaces_user_word();
    test_redefinition_of_primitive_is_rejected();
    test_failed_redefinition_keeps_old_definition();
    test_failed_rhs_preserves_caller_stack();
    test_contract_can_use_proven_uncontracted_effect();
    test_uncontracted_call_failure_restores_input_frame();
    test_failed_copy_rhs_releases_temporary_clone();
    test_failed_nested_method_restores_self_and_stack();
    test_failed_implicit_move_restores_direct_and_compiled_calls();
    test_compile_and_import_source_boundaries();
    test_file_read_returns_source_without_execution();
    return 0;
}
