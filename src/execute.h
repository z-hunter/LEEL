#ifndef LEEL_EXECUTE_H
#define LEEL_EXECUTE_H

#include "vm.h"

#include <stdio.h>

/* Execute one Block using its stored contract; failure restores its input stack suffix. */
bool leel_execute_block(LeelVm *vm, LeelBlock *block, FILE *output);
bool leel_execute_method(LeelVm *vm, LeelBlock *block, LeelBlock *receiver, FILE *output);
bool leel_execute_standard_method(LeelVm *vm, LeelBlock *block, FILE *output);
bool leel_execute_implicit_method(LeelVm *vm, LeelBlock *block, LeelBlock *receiver, FILE *output);
/* Execute the top stack Block, restoring that exact value if execution fails. */
bool leel_execute_stack_block(LeelVm *vm, FILE *output);

#endif
