#ifndef LEEL_CONTRACT_H
#define LEEL_CONTRACT_H

#include "lexer.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    char *name; /* NULL for a positional input */
    LeelValueType type;
} LeelContractInput;

typedef struct {
    LeelContractInput *inputs;
    size_t input_count;
    size_t input_capacity;
    LeelValueType *outputs;
    size_t output_count;
    size_t output_capacity;
} LeelContract;

typedef struct {
    LeelValueType type;
    /* Zero means identity is unknown; live Block IDs are nonzero and never reused. */
    uint64_t known_block_id;
} LeelAbstractValue;

typedef struct {
    LeelAbstractValue *values;
    size_t count;
} LeelAbstractEffect;

typedef enum {
    LEEL_CONTRACT_PARSE_OK,
    LEEL_CONTRACT_PARSE_INCOMPLETE,
    LEEL_CONTRACT_PARSE_ERROR
} LeelContractParseStatus;

typedef struct {
    const char *message;
    size_t line;
    size_t column;
    size_t token_index;
    bool out_of_memory;
} LeelContractError;

#define LEEL_CONTRACT_INIT { NULL, 0, 0, NULL, 0, 0 }

void leel_contract_clear(LeelContract *contract);
struct LeelVm;
struct LeelBlock;
bool leel_contract_validate_block(struct LeelVm *vm, struct LeelBlock *block,
                                  const LeelContract *contract);
bool leel_contract_infer_block_effect(struct LeelVm *vm, struct LeelBlock *block,
                                      LeelAbstractEffect *out);
void leel_contract_abstract_effect_clear(LeelAbstractEffect *effect);
LeelContractParseStatus leel_contract_parse(const LeelToken *tokens, size_t count,
                                             size_t start, size_t *end,
                                             LeelContract *out,
                                             LeelContractError *error);

#endif
