#ifndef LEEL_DISPLAY_H
#define LEEL_DISPLAY_H

#include "vm.h"

#include <stdio.h>

/* Print mode preserves the language's existing scalar/Block/Code representations. */
bool leel_display_print_value(FILE *output, const LeelValue *value);
bool leel_display_stack(FILE *output, const LeelVm *vm);
bool leel_display_words(FILE *output, const LeelVm *vm);
bool leel_display_see(FILE *output, const LeelVm *vm, const LeelValue *value);

#endif
