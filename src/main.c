#include "eval.h"

#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
#include <io.h>
#elif defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif

static void print_help(const char *program)
{
    printf("LEEL %s\nUsage: %s [--help|--version|script.leel]\n", LEEL_VERSION, program);
}

static bool stdin_is_terminal(void)
{
#if defined(_WIN32)
    return _isatty(0) != 0;
#elif defined(__unix__) || defined(__APPLE__)
    return isatty(STDIN_FILENO) != 0;
#else
    return false;
#endif
}

int main(int argc, char **argv)
{
    LeelVm vm;
    FILE *input = stdin;
    LeelStreamMode mode = LEEL_STREAM_REPL;
    bool interactive = false;
    int status;

    if (argc == 2 && strcmp(argv[1], "--help") == 0) {
        print_help(argv[0]);
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        puts(LEEL_VERSION);
        return 0;
    }
    if (argc > 2) {
        fprintf(stderr, "Usage: %s [--help|--version|script.leel]\n", argv[0]);
        return 2;
    }
    if (argc == 2) {
#if defined(_MSC_VER)
        if (fopen_s(&input, argv[1], "rb") != 0) {
            perror(argv[1]);
            return 1;
        }
#else
        input = fopen(argv[1], "rb");
        if (input == NULL) {
            perror(argv[1]);
            return 1;
        }
#endif
        mode = LEEL_STREAM_FILE;
    } else {
        interactive = stdin_is_terminal();
    }

    leel_vm_init(&vm);
    if (!vm.root.alive) {
        const LeelDiagnostic *diagnostic = leel_vm_diagnostic(&vm);
        fprintf(stderr, "error: %s\n", diagnostic != NULL ? diagnostic->message : "unable to initialize VM");
        if (mode == LEEL_STREAM_FILE) {
            (void)fclose(input);
        }
        leel_vm_destroy(&vm);
        return 1;
    }
    status = leel_run_stream(&vm, input, stdout, stderr, mode, interactive);
    if (mode == LEEL_STREAM_FILE && fclose(input) != 0) {
        perror("input close");
        status = 1;
    }
    leel_vm_destroy(&vm);
    return status;
}
