#ifndef LEEL_EXECUTE_H
#define LEEL_EXECUTE_H

#include "vm.h"

#include <stdio.h>

/* Execute one Block using its stored contract; failure restores its input stack suffix. */
bool leel_execute_block(LeelVm *vm, LeelBlock *block, FILE *output);

#endif
