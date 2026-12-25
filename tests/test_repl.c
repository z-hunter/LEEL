#include "eval.h"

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

static FILE *open_file(const char *name)
{
#if defined(_MSC_VER)
    FILE *stream = NULL;
    if (fopen_s(&stream, name, "w+b") != 0) {
        stream = NULL;
    }
#else
    FILE *stream = fopen(name, "w+b");
#endif
    check(stream != NULL, "open REPL test stream");
    return stream;
}

static void read_text(FILE *stream, char *buffer, size_t capacity)
{
    size_t length;

    check(fflush(stream) == 0 && fseek(stream, 0, SEEK_SET) == 0,
          "rewind REPL test stream");
    length = fread(buffer, 1, capacity - 1, stream);
    check(!ferror(stream) && length < capacity - 1, "read REPL test stream");
    buffer[length] = '\0';
}

static bool contains_after(const char *text, const char *marker, const char *value)
{
    const char *position = strstr(text, marker);
    return position != NULL && strstr(position, value) != NULL;
}

static void test_interactive_repl_session(void)
{
    static const char input[] =
        "square: ( int -- int ) {\n"
        "    dup *\n"
        "} ;\n"
        "5 square print\n"
        "[[say: { \"Hello World\" print } ;]] compile\n"
        "'say execute\n"
        "[=[[[Built block]] print]=] build-block execute\n"
        "[[Line\nBreak]] print\n"
        "42\n"
        ".s\n"
        "\"bad\" square\n"
        "7 print\n"
        "words\n"
        "'square see\n"
        "exit\n";
    static const char input_name[] = "leel-repl-stream-input.tmp";
    static const char output_name[] = "leel-repl-stream-output.tmp";
    static const char error_name[] = "leel-repl-stream-error.tmp";
    char output_text[8192];
    char error_text[1024];
    const char *contract;
    const char *body;
    FILE *input_stream = open_file(input_name);
    FILE *output_stream = open_file(output_name);
    FILE *error_stream = open_file(error_name);
    LeelVm vm;
    int status;

    check(fwrite(input, 1, sizeof(input) - 1, input_stream) == sizeof(input) - 1,
          "write interactive REPL input");
    check(fflush(input_stream) == 0 && fseek(input_stream, 0, SEEK_SET) == 0,
          "rewind interactive REPL input");

    leel_vm_init(&vm);
    status = leel_run_stream(&vm, input_stream, output_stream, error_stream,
                             LEEL_STREAM_REPL, true);
    read_text(output_stream, output_text, sizeof(output_text));
    read_text(error_stream, error_text, sizeof(error_text));
    contract = strstr(output_text, "contract:");
    body = contract != NULL ? strstr(contract, "body:") : NULL;

    check(status == 0, "interactive exit returns success after a recoverable error");
    check(strstr(output_text, "LEEL 0.0.2") != NULL, "interactive banner is printed");
    check(strstr(output_text, "> ") != NULL && strstr(output_text, "... ") != NULL,
          "primary and continuation prompts are printed");
    check(strstr(output_text, "ok\n") != NULL, "successful units receive an ok response");
    check(strstr(output_text, "25\n") != NULL, "multiline square definition executes");
    check(strstr(output_text, "Hello World\n") != NULL,
          "compile parses a declaration supplied as a long string");
    check(strstr(output_text, "Built block\n") != NULL,
          "build-block parses a long string containing another long string");
    check(strstr(output_text, "Line\nBreak\n") != NULL,
          "REPL joins a multiline long string through its closing delimiter");
    check(contains_after(output_text, "stack: [", "42"),
          ".s observes the persistent stack");
    check(strstr(output_text, "7\n") != NULL, "REPL accepts input after an error");
    check(contains_after(output_text, "Root:", "square")
              && strstr(output_text, "Words:") == NULL,
          "words lists the user definition");
    check(body != NULL && strstr(body, "[1]") != NULL && strstr(body, "dup") != NULL
              && strstr(body, "[2]") != NULL && strstr(body, "*") != NULL,
          "see displays the square contract and body");
    check(strstr(error_text, "type error") != NULL, "bad input reports a type diagnostic");
    check(vm.size == 2 && vm.values[0].type == LEEL_VALUE_INT
              && vm.values[0].as.integer == 42 && vm.values[1].type == LEEL_VALUE_STRING
              && leel_value_string_length(&vm.values[1]) == 3
              && memcmp(leel_value_string_bytes(&vm.values[1]), "bad", 3) == 0,
          "type failure leaves caller and rejected operand on the stack");

    leel_vm_destroy(&vm);
    check(fclose(input_stream) == 0 && fclose(output_stream) == 0 && fclose(error_stream) == 0,
          "close REPL test streams");
    check(remove(input_name) == 0 && remove(output_name) == 0 && remove(error_name) == 0,
          "remove REPL test streams");
}

static void test_incomplete_long_string_at_eof(void)
{
    static const char input[] = "[[unfinished";
    FILE *input_stream = open_file("leel-repl-incomplete-input.tmp");
    FILE *output_stream = open_file("leel-repl-incomplete-output.tmp");
    FILE *error_stream = open_file("leel-repl-incomplete-error.tmp");
    char error_text[256];
    LeelVm vm;

    check(fwrite(input, 1, sizeof(input) - 1, input_stream) == sizeof(input) - 1,
          "write incomplete long string input");
    check(fflush(input_stream) == 0 && fseek(input_stream, 0, SEEK_SET) == 0,
          "rewind incomplete long string input");
    leel_vm_init(&vm);
    (void)leel_run_stream(&vm, input_stream, output_stream, error_stream,
                          LEEL_STREAM_REPL, true);
    read_text(error_stream, error_text, sizeof(error_text));
    check(strstr(error_text, "unterminated string at EOF") != NULL,
          "REPL reports an unterminated long string at EOF");
    leel_vm_destroy(&vm);
    check(fclose(input_stream) == 0 && fclose(output_stream) == 0 && fclose(error_stream) == 0,
          "close incomplete long string streams");
    check(remove("leel-repl-incomplete-input.tmp") == 0
              && remove("leel-repl-incomplete-output.tmp") == 0
              && remove("leel-repl-incomplete-error.tmp") == 0,
          "remove incomplete long string streams");
}

int main(void)
{
    test_interactive_repl_session();
    test_incomplete_long_string_at_eof();
    return EXIT_SUCCESS;
}
