#ifndef LEEL_PRIMITIVES_H
#define LEEL_PRIMITIVES_H

#include "vm.h"

#include <stdio.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    LEEL_PRIMITIVE_TYPE_ANY,
    LEEL_PRIMITIVE_TYPE_INT,
    LEEL_PRIMITIVE_TYPE_T,
    LEEL_PRIMITIVE_TYPE_U,
    LEEL_PRIMITIVE_TYPE_BLOCK_OR_CODE,
    LEEL_PRIMITIVE_TYPE_BLOCK,
    LEEL_PRIMITIVE_TYPE_STRING
} LeelPrimitiveType;

typedef struct {
    uint8_t input_count;
    uint8_t output_count;
    LeelPrimitiveType inputs[2];
    LeelPrimitiveType outputs[2];
} LeelPrimitiveEffect;

typedef bool (*LeelPrimitiveHandler)(LeelVm *vm, FILE *output);

typedef struct {
    const char *name;
    LeelPrimitiveEffect effect;
    LeelPrimitiveHandler handler;
} LeelPrimitive;

const LeelPrimitive *leel_primitive_table(size_t *count);
const LeelPrimitive *leel_primitive_find(const char *name);
bool leel_primitive_execute(LeelVm *vm, const char *name, FILE *output);

#endif
