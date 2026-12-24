#include "eval.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TEST_STRING_LENGTH (256U * 1024U)
#define TEST_CALL_CHAIN_LENGTH 66U
#define TEST_FAILED_BUILDS 1000U
#define TEST_BLOCK_DEPTH 65U

static void check(bool condition, const char *message)
{
    if (!condition) {
        (void)fprintf(stderr, "FAIL: %s\n", message);
        exit(EXIT_FAILURE);
    }
}

static void append_text(char *buffer, size_t capacity, size_t *length,
                        const char *format, ...)
{
    va_list arguments;
    int written;

    va_start(arguments, format);
    written = vsnprintf(buffer + *length, capacity - *length, format, arguments);
    va_end(arguments);
    check(written >= 0 && (size_t)written < capacity - *length,
          "append generated stress program");
    *length += (size_t)written;
}

static void test_large_string_round_trip(void)
{
    const size_t suffix_length = sizeof(" print") - 1;
    const size_t source_length = TEST_STRING_LENGTH + suffix_length + 2;
    char *source = (char *)malloc(source_length + 1);
    char *output_bytes = (char *)malloc(TEST_STRING_LENGTH + 2);
    FILE *output = NULL;
    LeelVm vm;
    long output_length;

    check(source != NULL && output_bytes != NULL,
          "allocate large-string stress buffers");
#if defined(_MSC_VER)
    check(fopen_s(&output, "leel-stress-output.tmp", "w+b") == 0,
          "open large-string output");
#else
    output = fopen("leel-stress-output.tmp", "w+b");
    check(output != NULL, "open large-string output");
#endif
    source[0] = '"';
    memset(source + 1, 'x', TEST_STRING_LENGTH);
    source[TEST_STRING_LENGTH + 1] = '"';
    memcpy(source + TEST_STRING_LENGTH + 2, " print", suffix_length);
    source[source_length] = '\0';

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, source_length, output, false) == LEEL_EVAL_OK,
          "evaluate a large string literal");
    check(vm.size == 0, "print consumes the large string");
    check(fflush(output) == 0 && fseek(output, 0, SEEK_END) == 0,
          "seek large-string output");
    output_length = ftell(output);
    check(output_length == (long)(TEST_STRING_LENGTH + 1),
          "large string output length is preserved");
    check(fseek(output, 0, SEEK_SET) == 0
              && fread(output_bytes, 1, TEST_STRING_LENGTH + 1, output)
                  == TEST_STRING_LENGTH + 1,
          "read large-string output");
    check(output_bytes[0] == 'x' && output_bytes[TEST_STRING_LENGTH - 1] == 'x'
              && output_bytes[TEST_STRING_LENGTH] == '\n',
          "large string output retains content and newline");

    leel_vm_destroy(&vm);
    check(fclose(output) == 0, "close large-string output");
    check(remove("leel-stress-output.tmp") == 0, "remove large-string output");
    free(output_bytes);
    free(source);
}

static void test_parser_depth_limit(void)
{
    const size_t source_length = TEST_BLOCK_DEPTH * 2;
    char *source = (char *)malloc(source_length + 1);
    LeelVm vm;
    size_t index;
    const LeelDiagnostic *diagnostic;

    check(source != NULL, "allocate deep Block source");
    for (index = 0; index < TEST_BLOCK_DEPTH; index++) source[index] = '{';
    for (index = 0; index < TEST_BLOCK_DEPTH; index++) source[TEST_BLOCK_DEPTH + index] = '}';
    source[source_length] = '\0';

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, source_length, stdout, false) == LEEL_EVAL_ERROR,
          "reject parser nesting beyond the Block limit");
    diagnostic = leel_vm_diagnostic(&vm);
    check(diagnostic != NULL && diagnostic->message != NULL
              && strstr(diagnostic->message, "Block nesting limit exceeded") != NULL,
          "report Block nesting limit");
    check(vm.size == 0 && vm.root.named_count == 0 && vm.root.child_count == 0,
          "deep parse failure leaves Root and stack unchanged");

    leel_vm_destroy(&vm);
    free(source);
}

static void test_call_depth_limit(void)
{
    const size_t capacity = TEST_CALL_CHAIN_LENGTH * 48 + 64;
    char *source = (char *)malloc(capacity);
    size_t length = 0;
    size_t index;
    LeelVm vm;
    const LeelDiagnostic *diagnostic;

    check(source != NULL, "allocate long call-chain source");
    for (index = 0; index < TEST_CALL_CHAIN_LENGTH; index++) {
        if (index == 0) {
            append_text(source, capacity, &length,
                        "w%lu: ( int -- int ) { } ;\n", (unsigned long)index);
        } else {
            append_text(source, capacity, &length,
                        "w%lu: ( int -- int ) { w%lu } ;\n",
                        (unsigned long)index, (unsigned long)(index - 1));
        }
    }
    append_text(source, capacity, &length, "5 w%lu", (unsigned long)(TEST_CALL_CHAIN_LENGTH - 1));

    leel_vm_init(&vm);
    check(leel_eval_unit(&vm, source, length, stdout, false) == LEEL_EVAL_ERROR,
          "reject a call chain beyond the runtime depth limit");
    diagnostic = leel_vm_diagnostic(&vm);
    check(diagnostic != NULL && diagnostic->message != NULL
              && strstr(diagnostic->message, "Block call depth limit exceeded") != NULL,
          "report Block call depth limit");
    check(vm.size == 1 && vm.values[0].type == LEEL_VALUE_INT
              && vm.values[0].as.integer == 5,
          "call depth failure restores its input stack");

    leel_vm_destroy(&vm);
    free(source);
}

static void test_repeated_failed_construction_cleanup(void)
{
    static const char source[] = "bad: { child: { 1 } ; child: { 2 } ; } ;";
    size_t index;
    LeelVm vm;

    leel_vm_init(&vm);
    for (index = 0; index < TEST_FAILED_BUILDS; index++) {
        check(leel_eval_unit(&vm, source, sizeof(source) - 1, stdout, false) == LEEL_EVAL_ERROR,
              "reject duplicate child during Block construction");
        check(vm.root.named_count == 0 && vm.root.child_count == 0 && vm.size == 0,
              "failed construction restores Root and stack");
    }
    leel_vm_destroy(&vm);
}

int main(void)
{
    test_large_string_round_trip();
    test_parser_depth_limit();
    test_call_depth_limit();
    test_repeated_failed_construction_cleanup();
    return EXIT_SUCCESS;
}
