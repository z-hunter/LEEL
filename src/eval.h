#ifndef LEEL_EVAL_H
#define LEEL_EVAL_H

#include "vm.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

typedef enum {
    LEEL_EVAL_OK = 0,
    LEEL_EVAL_INCOMPLETE,
    LEEL_EVAL_ERROR,
    LEEL_EVAL_EXIT
} LeelEvalStatus;

typedef enum {
    LEEL_STREAM_REPL = 0,
    LEEL_STREAM_FILE
} LeelStreamMode;

LeelEvalStatus leel_eval_unit(LeelVm *vm, const void *source, size_t length,
                              FILE *output, bool allow_exit);
LeelEvalStatus leel_compile_source(LeelVm *vm, const void *source, size_t length, FILE *output);
LeelEvalStatus leel_import_source(LeelVm *vm, const void *source, size_t length,
                                  FILE *output, LeelValue *result);
int leel_run_stream(LeelVm *vm, FILE *input, FILE *output, FILE *errors,
                    LeelStreamMode mode, bool interactive);

#endif
