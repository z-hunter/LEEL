#include "contract.h"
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

static LeelToken token(LeelTokenType type, const char *text, size_t line)
{
    LeelToken value = LEEL_TOKEN_INIT;
    value.type = type;
    value.source = (const unsigned char *)text;
    value.length = text != NULL ? strlen(text) : 0;
    value.line = line;
    value.column = 1;
    return value;
}

static void test_contract_shape(void)
{
    LeelToken tokens[] = {
        token(LEEL_TOKEN_LPAREN, NULL, 1), token(LEEL_TOKEN_NAME, "int", 1),
        token(LEEL_TOKEN_NAME, "n", 1), token(LEEL_TOKEN_COLON, NULL, 1),
        token(LEEL_TOKEN_NAME, "string", 1),
        token(LEEL_TOKEN_CONTRACT_SEPARATOR, NULL, 1),
        token(LEEL_TOKEN_NAME, "Block", 1), token(LEEL_TOKEN_NAME, "Code", 1),
        token(LEEL_TOKEN_RPAREN, NULL, 1)
    };
    LeelContract contract = LEEL_CONTRACT_INIT;
    LeelToken capital_string[] = {
        token(LEEL_TOKEN_LPAREN, NULL, 1), token(LEEL_TOKEN_NAME, "String", 1),
        token(LEEL_TOKEN_CONTRACT_SEPARATOR, NULL, 1),
        token(LEEL_TOKEN_NAME, "string", 1), token(LEEL_TOKEN_RPAREN, NULL, 1)
    };
    LeelContractError error = {0};
    size_t end = 0;

    check(leel_contract_parse(tokens, sizeof(tokens) / sizeof(tokens[0]), 0,
                              &end, &contract, &error) == LEEL_CONTRACT_PARSE_OK,
          "parse positional and named inputs with all contract types");
    check(end == 9 && contract.input_count == 2 && contract.output_count == 2,
          "preserve contract shape counts and end position");
    check(contract.inputs[0].name == NULL && contract.inputs[0].type == LEEL_VALUE_INT,
          "preserve positional input");
    check(strcmp(contract.inputs[1].name, "n") == 0
              && contract.inputs[1].type == LEEL_VALUE_STRING,
          "preserve named input and type");
    check(contract.outputs[0] == LEEL_VALUE_BLOCK
              && contract.outputs[1] == LEEL_VALUE_CODE,
          "preserve output types in order");
    leel_contract_clear(&contract);
    check(contract.inputs == NULL && contract.outputs == NULL, "clear owned contract data");
    check(leel_contract_parse(capital_string,
                              sizeof(capital_string) / sizeof(capital_string[0]), 0,
                              NULL, &contract, &error) == LEEL_CONTRACT_PARSE_OK
              && contract.inputs[0].type == LEEL_VALUE_STRING
              && contract.outputs[0] == LEEL_VALUE_STRING,
          "accept String as an alias for string in contract positions");
    leel_contract_clear(&contract);
}

static void test_duplicate_name(void)
{
    LeelToken tokens[] = {
        token(LEEL_TOKEN_LPAREN, NULL, 1), token(LEEL_TOKEN_NAME, "n", 1),
        token(LEEL_TOKEN_COLON, NULL, 1), token(LEEL_TOKEN_NAME, "int", 1),
        token(LEEL_TOKEN_NAME, "n", 1), token(LEEL_TOKEN_COLON, NULL, 1),
        token(LEEL_TOKEN_NAME, "Block", 1), token(LEEL_TOKEN_CONTRACT_SEPARATOR, NULL, 1),
        token(LEEL_TOKEN_RPAREN, NULL, 1)
    };
    LeelContract contract = LEEL_CONTRACT_INIT;
    LeelContractError error = {0};

    check(leel_contract_parse(tokens, sizeof(tokens) / sizeof(tokens[0]), 0,
                              NULL, &contract, &error) == LEEL_CONTRACT_PARSE_ERROR,
          "reject duplicate input names");
    check(error.message != NULL && strcmp(error.message, "duplicate named contract input") == 0,
          "report duplicate binding diagnostic");
    leel_contract_clear(&contract);
}

static void test_bad_shape_and_incomplete(void)
{
    LeelToken malformed[] = {
        token(LEEL_TOKEN_LPAREN, NULL, 1), token(LEEL_TOKEN_NAME, "int", 1),
        token(LEEL_TOKEN_RPAREN, NULL, 1)
    };
    LeelToken partial[] = { token(LEEL_TOKEN_LPAREN, NULL, 1),
                            token(LEEL_TOKEN_NAME, "int", 1) };
    LeelContract contract = LEEL_CONTRACT_INIT;
    LeelContractError error = {0};

    check(leel_contract_parse(malformed, 3, 0, NULL, &contract, &error)
              == LEEL_CONTRACT_PARSE_ERROR, "reject missing effect separator");
    check(error.message != NULL && strcmp(error.message, "contract is missing '--'") == 0,
          "report malformed shape");
    check(leel_contract_parse(partial, 2, 0, NULL, &contract, NULL)
              == LEEL_CONTRACT_PARSE_INCOMPLETE, "distinguish incomplete contract");
}

static void test_explicit_definition_is_published_after_validation(void)
{
    static const char source[] = "square: ( int -- int ) { dup * } ;";
    LeelVm vm;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, sizeof(source) - 1, stdout, false) == LEEL_EVAL_OK,
          "validate and publish a well-formed explicit contract");
    check(vm.root.named_count == 1 && vm.root.named[0].value.type == LEEL_VALUE_BLOCK
              && vm.root.named[0].value.as.block->has_contract,
          "publish only the validated callable Block");
    leel_vm_destroy(&vm);
}

static void test_contract_block_ownership_and_cleanup(void)
{
    LeelToken tokens[] = {
        token(LEEL_TOKEN_LPAREN, NULL, 1), token(LEEL_TOKEN_NAME, "int", 1),
        token(LEEL_TOKEN_CONTRACT_SEPARATOR, NULL, 1),
        token(LEEL_TOKEN_NAME, "Block", 1), token(LEEL_TOKEN_RPAREN, NULL, 1)
    };
    LeelContract contract = LEEL_CONTRACT_INIT;
    LeelBlock block;

    check(leel_contract_parse(tokens, 5, 0, NULL, &contract, NULL) == LEEL_CONTRACT_PARSE_OK,
          "parse contract for Block ownership");
    check(leel_block_init(&block, 0) == LEEL_BLOCK_OK, "initialize contract owner Block");
    check(leel_block_set_contract(&block, &contract) == LEEL_BLOCK_OK,
          "move contract shape into Block metadata");
    check(contract.inputs == NULL && leel_block_contract(&block) != NULL
              && leel_block_contract(&block)->outputs[0] == LEEL_VALUE_BLOCK,
          "Block owns the complete contract shape");
    leel_block_destroy(&block);
    check(block.contract.inputs == NULL && block.contract.outputs == NULL && !block.has_contract,
          "Block invalidation releases contract allocations");
}

static void test_duplicate_binding_diagnostic_at_evaluator_boundary(void)
{
    static const char source[] = "bad: ( n:int n:Block -- ) { } ;";
    LeelVm vm;
    const LeelDiagnostic *diagnostic;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, sizeof(source) - 1, stdout, false) == LEEL_EVAL_ERROR,
          "reject duplicate contract binding in declaration syntax");
    diagnostic = leel_vm_diagnostic(&vm);
    check(diagnostic != NULL && strstr(diagnostic->message, "duplicate named contract input") != NULL,
          "surface duplicate contract binding diagnostic");
    check(vm.root.named_count == 0, "malformed contract definition remains unpublished");
    leel_vm_destroy(&vm);
}

static void test_block_or_code_primitive_effect(void)
{
    static const char source[] =
        "inspect-code: ( Code -- ) { see } ; "
        "inspect-block: ( Block -- ) { see } ;";
    LeelVm vm;

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, sizeof(source) - 1, stdout, false) == LEEL_EVAL_OK,
          "abstract see effect accepts Code and Block contract inputs");
    check(vm.root.named_count == 2, "publish both inspected contract words");
    leel_vm_destroy(&vm);
}

int main(void)
{
    test_contract_shape();
    test_duplicate_name();
    test_bad_shape_and_incomplete();
    test_explicit_definition_is_published_after_validation();
    test_contract_block_ownership_and_cleanup();
    test_duplicate_binding_diagnostic_at_evaluator_boundary();
    test_block_or_code_primitive_effect();
    return 0;
}
