#include "contract.h"

#include "block.h"
#include "primitives.h"
#include "storage.h"
#include "vm.h"

#include <stdlib.h>
#include <string.h>

/* Prevent cyclic known-Block references from recursing forever during inference. */
#define LEEL_MAX_EFFECT_DEPTH 64u

static void set_error(LeelContractError *error, const LeelToken *tokens,
                      const LeelToken *token, const char *message)
{
    if (error != NULL) {
        error->message = message;
        error->line = token != NULL ? token->line : 0;
        error->column = token != NULL ? token->column : 0;
        error->token_index = token != NULL ? (size_t)(token - tokens) : 0;
    }
}

static void set_oom(LeelContractError *error, const LeelToken *tokens,
                    const LeelToken *token, const char *message)
{
    set_error(error, tokens, token, message);
    if (error != NULL) error->out_of_memory = true;
}

void leel_contract_clear(LeelContract *contract)
{
    size_t index;
    if (contract == NULL) return;
    for (index = 0; index < contract->input_count; index++) {
        free(contract->inputs[index].name);
    }
    free(contract->inputs);
    free(contract->outputs);
    *contract = (LeelContract)LEEL_CONTRACT_INIT;
}

static bool token_name(const LeelToken *token, const char *name)
{
    size_t length = strlen(name);
    return token->type == LEEL_TOKEN_NAME && token->length == length
        && memcmp(token->source, name, length) == 0;
}

static bool parse_type(const LeelToken *token, LeelValueType *out)
{
    static const char *const names[] = { "int", "String", "string", "Block", "Code" };
    static const LeelValueType types[] = {
        LEEL_VALUE_INT, LEEL_VALUE_STRING, LEEL_VALUE_STRING,
        LEEL_VALUE_BLOCK, LEEL_VALUE_CODE
    };
    size_t index;
    for (index = 0; index < sizeof(names) / sizeof(names[0]); index++) {
        if (token_name(token, names[index])) {
            *out = types[index];
            return true;
        }
    }
    return false;
}

static char *copy_name(const LeelToken *token)
{
    char *copy;
    if (token->length == SIZE_MAX) return NULL;
    copy = (char *)malloc(token->length + 1);
    if (copy == NULL) return NULL;
    memcpy(copy, token->source, token->length);
    copy[token->length] = 0;
    return copy;
}

static bool append_input(LeelContract *contract, LeelContractInput input)
{
    void *grown;
    size_t capacity;
    if (contract->input_count == SIZE_MAX
            || !leel_storage_reserve(contract->inputs, contract->input_capacity,
                                     contract->input_count + 1, sizeof(*contract->inputs),
                                     &grown, &capacity)) return false;
    contract->inputs = (LeelContractInput *)grown;
    contract->input_capacity = capacity;
    contract->inputs[contract->input_count++] = input;
    return true;
}

static bool append_output(LeelContract *contract, LeelValueType output)
{
    void *grown;
    size_t capacity;
    if (contract->output_count == SIZE_MAX
            || !leel_storage_reserve(contract->outputs, contract->output_capacity,
                                     contract->output_count + 1, sizeof(*contract->outputs),
                                     &grown, &capacity)) return false;
    contract->outputs = (LeelValueType *)grown;
    contract->output_capacity = capacity;
    contract->outputs[contract->output_count++] = output;
    return true;
}

static bool duplicate_input_name(const LeelContract *contract, const LeelToken *token)
{
    size_t index;
    for (index = 0; index < contract->input_count; index++) {
        const char *name = contract->inputs[index].name;
        if (name != NULL && strlen(name) == token->length
                && memcmp(name, token->source, token->length) == 0) return true;
    }
    return false;
}

LeelContractParseStatus leel_contract_parse(const LeelToken *tokens, size_t count,
                                             size_t start, size_t *end,
                                             LeelContract *out,
                                             LeelContractError *error)
{
    LeelContract contract = LEEL_CONTRACT_INIT;
    size_t position = start;
    bool outputs = false;

    if (out == NULL || out->inputs != NULL || out->outputs != NULL
            || (tokens == NULL && count != 0)) return LEEL_CONTRACT_PARSE_ERROR;
    if (position >= count) return LEEL_CONTRACT_PARSE_INCOMPLETE;
    if (tokens[position].type != LEEL_TOKEN_LPAREN) {
        set_error(error, tokens, &tokens[position], "expected '(' before contract");
        return LEEL_CONTRACT_PARSE_ERROR;
    }
    position++;
    while (position < count) {
        const LeelToken *token = &tokens[position];
        LeelValueType type;
        LeelContractInput input = { NULL, LEEL_VALUE_NONE };

        if (token->type == LEEL_TOKEN_RPAREN) {
            if (!outputs) {
                set_error(error, tokens, token, "contract is missing '--'");
                goto fail;
            }
            if (end != NULL) *end = position + 1;
            *out = contract;
            return LEEL_CONTRACT_PARSE_OK;
        }
        if (token->type == LEEL_TOKEN_CONTRACT_SEPARATOR) {
            if (outputs) {
                set_error(error, tokens, token, "contract has more than one '--'");
                goto fail;
            }
            outputs = true;
            position++;
            continue;
        }
        if (!outputs && token->type == LEEL_TOKEN_NAME && position + 1 < count
                && tokens[position + 1].type == LEEL_TOKEN_COLON) {
            const LeelToken *binding = token;
            token = &tokens[position + 2 < count ? position + 2 : position + 1];
            if (position + 2 >= count) {
                set_error(error, tokens, binding, "expected a type after named contract input");
                goto fail;
            }
            if (!parse_type(token, &type)) {
                set_error(error, tokens, token, "unknown contract type");
                goto fail;
            }
            if (duplicate_input_name(&contract, binding)) {
                set_error(error, tokens, binding, "duplicate named contract input");
                goto fail;
            }
            input.name = copy_name(binding);
            if (input.name == NULL) {
                set_oom(error, tokens, binding, "unable to store contract input name");
                goto fail;
            }
            input.type = type;
            if (!append_input(&contract, input)) {
                free(input.name);
                set_oom(error, tokens, binding, "unable to grow contract inputs");
                goto fail;
            }
            position += 3;
            continue;
        }
        if (!parse_type(token, &type)) {
            set_error(error, tokens, token, "unknown contract type");
            goto fail;
        }
        if (outputs) {
            if (!append_output(&contract, type)) {
                set_oom(error, tokens, token, "unable to grow contract outputs");
                goto fail;
            }
        } else {
            input.type = type;
            if (!append_input(&contract, input)) {
                set_oom(error, tokens, token, "unable to grow contract inputs");
                goto fail;
            }
        }
        position++;
    }
    leel_contract_clear(&contract);
    return LEEL_CONTRACT_PARSE_INCOMPLETE;

fail:
    leel_contract_clear(&contract);
    return LEEL_CONTRACT_PARSE_ERROR;
}

typedef struct {
    LeelAbstractValue *values;
    size_t count;
    size_t capacity;
} AbstractStack;

static bool analysis_error(LeelVm *vm, const char *message)
{
    LeelErrorCategory category = strstr(message, "underflow") != NULL
        ? LEEL_ERROR_STACK_UNDERFLOW : LEEL_ERROR_TYPE;
    return leel_vm_set_diagnostic(vm, category, message);
}

static bool abstract_push(LeelVm *vm, AbstractStack *stack, LeelAbstractValue value)
{
    void *grown;
    size_t capacity;
    if (stack->count == SIZE_MAX
            || !leel_storage_reserve(stack->values, stack->capacity, stack->count + 1,
                                     sizeof(*stack->values), &grown, &capacity)) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_OUT_OF_MEMORY,
                                      "unable to grow abstract stack");
    }
    stack->values = (LeelAbstractValue *)grown;
    stack->capacity = capacity;
    stack->values[stack->count++] = value;
    return true;
}

static LeelAbstractValue abstract_from_value(const LeelValue *value)
{
    LeelAbstractValue result = { value->type, 0 };
    if (value->type == LEEL_VALUE_BLOCK && leel_block_is_alive(value->as.block)) {
        result.known_block_id = value->as.block->id;
    }
    return result;
}

static bool resolve_code_slot(LeelVm *vm, const LeelCode *code,
                              LeelBlock **owner, LeelBlockSlotRef *slot,
                              LeelValue *value)
{
    LeelBlockStatus status;
    if (code->operand == 0) {
        return analysis_error(vm, "compiled slot has no owner identity");
    }
    status = leel_block_resolve_id(&vm->root, code->operand, owner);
    if (status != LEEL_BLOCK_OK) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                      "compiled slot owner is no longer live");
    }
    if (code->slot_kind != LEEL_BLOCK_SLOT_NAMED
            && code->slot_kind != LEEL_BLOCK_SLOT_NUMERIC) {
        return analysis_error(vm, "compiled slot has an invalid kind");
    }
    *slot = (LeelBlockSlotRef){ (LeelBlockSlotKind)code->slot_kind,
                                code->slot_index, code->operand };
    status = leel_block_read(*owner, *slot, value);
    if (status != LEEL_BLOCK_OK) {
        return leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                      "compiled slot is no longer valid");
    }
    return true;
}

static bool apply_primitive(LeelVm *vm, AbstractStack *stack,
                            const LeelPrimitive *primitive)
{
    const LeelPrimitiveEffect *effect = &primitive->effect;
    LeelAbstractValue variables[2] = {{LEEL_VALUE_NONE, 0}, {LEEL_VALUE_NONE, 0}};
    bool bound[2] = {false, false};
    LeelAbstractValue input[2];
    size_t base;
    size_t index;

    if (effect->input_count > 2 || effect->output_count > 2) {
        return analysis_error(vm, "primitive effect exceeds supported arity");
    }
    if (stack->count < effect->input_count) {
        return analysis_error(vm, "abstract stack underflow");
    }
    base = stack->count - effect->input_count;
    for (index = 0; index < effect->input_count; index++) {
        LeelPrimitiveType type = effect->inputs[index];
        input[index] = stack->values[base + index];
        if (type == LEEL_PRIMITIVE_TYPE_INT && input[index].type != LEEL_VALUE_INT) {
            return analysis_error(vm, "primitive input type mismatch");
        }
        if (type == LEEL_PRIMITIVE_TYPE_BLOCK && input[index].type != LEEL_VALUE_BLOCK) {
            return analysis_error(vm, "primitive input requires a Block");
        }
        if (type == LEEL_PRIMITIVE_TYPE_STRING && input[index].type != LEEL_VALUE_STRING) {
            return analysis_error(vm, "primitive input requires a String");
        }
        if (type == LEEL_PRIMITIVE_TYPE_BLOCK_OR_CODE
                && input[index].type != LEEL_VALUE_BLOCK
                && input[index].type != LEEL_VALUE_CODE) {
            return analysis_error(vm, "primitive requires a Block or Code value");
        }
        if (type == LEEL_PRIMITIVE_TYPE_T || type == LEEL_PRIMITIVE_TYPE_U) {
            size_t variable = type == LEEL_PRIMITIVE_TYPE_T ? 0 : 1;
            if (bound[variable] && variables[variable].type != input[index].type) {
                return analysis_error(vm, "polymorphic primitive input type mismatch");
            }
            variables[variable] = input[index];
            bound[variable] = true;
        }
    }
    stack->count = base;
    for (index = 0; index < effect->output_count; index++) {
        LeelAbstractValue output = { LEEL_VALUE_NONE, 0 };
        LeelPrimitiveType type = effect->outputs[index];
        if (type == LEEL_PRIMITIVE_TYPE_INT) {
            output.type = LEEL_VALUE_INT;
        } else if (type == LEEL_PRIMITIVE_TYPE_BLOCK) {
            output.type = LEEL_VALUE_BLOCK;
        } else if (type == LEEL_PRIMITIVE_TYPE_STRING) {
            output.type = LEEL_VALUE_STRING;
        } else if (type == LEEL_PRIMITIVE_TYPE_T || type == LEEL_PRIMITIVE_TYPE_U) {
            size_t variable = type == LEEL_PRIMITIVE_TYPE_T ? 0 : 1;
            if (!bound[variable]) {
                return analysis_error(vm, "primitive output uses an unbound type variable");
            }
            output = variables[variable];
        } else {
            return analysis_error(vm, "primitive has an unknown output type");
        }
        if (!abstract_push(vm, stack, output)) return false;
    }
    return true;
}

static bool apply_contract(LeelVm *vm, AbstractStack *stack, const LeelContract *contract)
{
    size_t base;
    size_t index;
    if (contract == NULL || stack->count < contract->input_count) {
        return analysis_error(vm, "abstract stack underflow at contracted call");
    }
    base = stack->count - contract->input_count;
    for (index = 0; index < contract->input_count; index++) {
        if (stack->values[base + index].type != contract->inputs[index].type) {
            return analysis_error(vm, "contracted call input type mismatch");
        }
    }
    stack->count = base;
    for (index = 0; index < contract->output_count; index++) {
        LeelAbstractValue output = { contract->outputs[index], 0 };
        if (!abstract_push(vm, stack, output)) return false;
    }
    return true;
}

static bool analyze_block(LeelVm *vm, LeelBlock *block, const LeelContract *contract,
                          LeelAbstractEffect *inferred, unsigned depth);
static bool transfer_body(LeelVm *vm, AbstractStack *stack,
                          const LeelContract *contract, LeelBlock *block,
                          unsigned depth);

static bool transfer_code(LeelVm *vm, AbstractStack *stack,
                          const LeelContract *contract, const LeelCode *code,
                          unsigned depth)
{
    size_t primitive_count;
    const LeelPrimitive *primitives = leel_primitive_table(&primitive_count);
    LeelBlock *owner;
    LeelBlockSlotRef slot;
    LeelValue target = LEEL_VALUE_INIT;
    LeelAbstractValue abstract;

    switch (code->opcode) {
    case LEEL_CODE_PRIMITIVE:
        if (code->operand > (uint64_t)SIZE_MAX || (size_t)code->operand >= primitive_count) {
            return analysis_error(vm, "unknown primitive Code operation");
        }
        return apply_primitive(vm, stack, &primitives[(size_t)code->operand]);
    case LEEL_CODE_READ_LOCAL:
        if (contract == NULL || code->operand > (uint64_t)SIZE_MAX
                || (size_t)code->operand >= contract->input_count) {
            return analysis_error(vm, "local input is unavailable in this Block");
        }
        abstract = (LeelAbstractValue){ contract->inputs[(size_t)code->operand].type, 0 };
        return abstract_push(vm, stack, abstract);
    case LEEL_CODE_READ_LOCAL_FIELD:
        if (contract == NULL || code->operand > (uint64_t)SIZE_MAX
                || (size_t)code->operand >= contract->input_count
                || contract->inputs[(size_t)code->operand].type != LEEL_VALUE_BLOCK
                || (code->slot_kind == LEEL_BLOCK_SLOT_NAMED && code->key == NULL)
                || (code->slot_kind == LEEL_BLOCK_SLOT_NUMERIC && code->slot_index == 0)
                || (code->slot_kind != LEEL_BLOCK_SLOT_NAMED
                    && code->slot_kind != LEEL_BLOCK_SLOT_NUMERIC)) {
            return analysis_error(vm, "dynamic field input is unavailable or invalid");
        }
        /* The field type belongs to the runtime Block, so only type-free use is verifiable. */
        return abstract_push(vm, stack, (LeelAbstractValue){ LEEL_VALUE_NONE, 0 });
    case LEEL_CODE_READ_SELF:
        return abstract_push(vm, stack, (LeelAbstractValue){ LEEL_VALUE_BLOCK, 0 });
    case LEEL_CODE_READ_SELF_SLOT:
    case LEEL_CODE_WRITE_SELF_SLOT:
        if (leel_block_resolve_id(&vm->root, code->operand, &owner) != LEEL_BLOCK_OK) {
            return analysis_error(vm, "self field template is no longer live");
        }
        slot = (LeelBlockSlotRef){ (LeelBlockSlotKind)code->slot_kind,
                                   code->slot_index, owner->id };
        if (leel_block_read(owner, slot, &target) != LEEL_BLOCK_OK) {
            return analysis_error(vm, "self field template slot is invalid");
        }
        abstract = abstract_from_value(&target);
        leel_value_clear(&target);
        if (code->opcode == LEEL_CODE_READ_SELF_SLOT) return abstract_push(vm, stack, abstract);
        if (stack->count == 0) return analysis_error(vm, "abstract stack underflow at self field write");
        if (stack->values[stack->count - 1].type != abstract.type) {
            return analysis_error(vm, "self field write type mismatch");
        }
        stack->count--;
        return true;
    case LEEL_CODE_REF_PRIMITIVE:
        if (code->operand > (uint64_t)SIZE_MAX || (size_t)code->operand >= primitive_count) {
            return analysis_error(vm, "unknown primitive reference");
        }
        return abstract_push(vm, stack, (LeelAbstractValue){ LEEL_VALUE_CODE, 0 });
    case LEEL_CODE_READ_SLOT:
    case LEEL_CODE_REF_SLOT:
        if (!resolve_code_slot(vm, code, &owner, &slot, &target)) return false;
        if (code->opcode == LEEL_CODE_REF_SLOT
                && target.type != LEEL_VALUE_BLOCK && target.type != LEEL_VALUE_CODE) {
            leel_value_clear(&target);
            return analysis_error(vm, "reference target is not a Block or Code");
        }
        abstract = abstract_from_value(&target);
        leel_value_clear(&target);
        return abstract_push(vm, stack, abstract);
    case LEEL_CODE_WRITE_SLOT:
        if (!resolve_code_slot(vm, code, &owner, &slot, &target)) return false;
        if (target.type != LEEL_VALUE_INT && target.type != LEEL_VALUE_STRING) {
            leel_value_clear(&target);
            return analysis_error(vm, "write target is not a scalar slot");
        }
        if (slot.kind == LEEL_BLOCK_SLOT_NUMERIC && owner->numeric_code_sealed) {
            leel_value_clear(&target);
            return analysis_error(vm, "write target is immutable numeric Code");
        }
        {
            LeelValueType target_type = target.type;
            leel_value_clear(&target);
            if (stack->count == 0) return analysis_error(vm, "abstract stack underflow at write");
            if (stack->values[stack->count - 1].type != target_type) {
                return analysis_error(vm, "write value type mismatch");
            }
        }
        stack->count--;
        return true;
    case LEEL_CODE_CALL_SLOT:
    case LEEL_CODE_CALL_METHOD:
    case LEEL_CODE_CALL_STANDARD_METHOD:
    case LEEL_CODE_CALL_IMPLICIT_METHOD:
        if (!resolve_code_slot(vm, code, &owner, &slot, &target)) return false;
        if (target.type != LEEL_VALUE_BLOCK || target.as.block == NULL
                || !leel_block_is_alive(target.as.block)) {
            leel_value_clear(&target);
            return analysis_error(vm, "call target is not a live Block");
        }
        {
            const LeelContract *callee = leel_block_contract(target.as.block);
            bool ok = true;
            if (code->opcode == LEEL_CODE_CALL_IMPLICIT_METHOD) {
                size_t input_count = callee != NULL ? callee->input_count : 0;
                if (input_count == 0 || input_count > stack->count) {
                    leel_value_clear(&target);
                    return analysis_error(vm, "implicit method needs a receiver contract");
                }
                LeelAbstractValue receiver = stack->values[stack->count - 1];
                memmove(&stack->values[stack->count - input_count + 1],
                        &stack->values[stack->count - input_count],
                        (input_count - 1) * sizeof(*stack->values));
                stack->values[stack->count - input_count] = receiver;
            }
            if (callee != NULL) {
                ok = apply_contract(vm, stack, callee);
            } else {
                ok = transfer_body(vm, stack, NULL, target.as.block, depth + 1);
            }
            leel_value_clear(&target);
            return ok;
        }
    case LEEL_CODE_EXECUTE:
        if (stack->count == 0) return analysis_error(vm, "abstract stack underflow at execute");
        abstract = stack->values[--stack->count];
        if (abstract.type != LEEL_VALUE_BLOCK || abstract.known_block_id == 0) {
            return analysis_error(vm, "execute requires a statically known Block");
        }
        if (depth >= LEEL_MAX_EFFECT_DEPTH) {
            return analysis_error(vm, "nested Block effect exceeds inference depth limit");
        }
        if (leel_block_resolve_id(&vm->root, abstract.known_block_id, &owner) != LEEL_BLOCK_OK) {
            return analysis_error(vm, "executed Block is no longer live");
        }
        if (owner->has_contract) {
            return apply_contract(vm, stack, leel_block_contract(owner));
        }
        {
            LeelAbstractEffect effect = {0};
            size_t index;
            bool ok = analyze_block(vm, owner, NULL, &effect, depth + 1);
            for (index = 0; ok && index < effect.count; index++) {
                ok = abstract_push(vm, stack, effect.values[index]);
            }
            leel_contract_abstract_effect_clear(&effect);
            return ok;
        }
    default:
        return analysis_error(vm, "unknown Code operation in contracted Block");
    }
}

static bool transfer_body(LeelVm *vm, AbstractStack *stack,
                          const LeelContract *contract, LeelBlock *block,
                          unsigned depth)
{
    size_t index;
    if (depth > LEEL_MAX_EFFECT_DEPTH) {
        return analysis_error(vm, "nested Block effect exceeds inference depth limit");
    }
    for (index = 0; index < block->numeric_count; index++) {
        const LeelValue *value = &block->numeric[index];
        bool ok = value->type == LEEL_VALUE_CODE
            ? transfer_code(vm, stack, contract, &value->as.code, depth)
            : abstract_push(vm, stack, abstract_from_value(value));
        if (!ok) return false;
    }
    return true;
}

static bool analyze_block(LeelVm *vm, LeelBlock *block, const LeelContract *contract,
                          LeelAbstractEffect *inferred, unsigned depth)
{
    AbstractStack stack = {0};
    size_t index;
    bool ok = true;

    if (vm == NULL || block == NULL || !leel_block_is_alive(block)) {
        return vm != NULL ? analysis_error(vm, "cannot validate an invalid Block") : false;
    }
    if (contract != NULL) {
        for (index = 0; index < contract->input_count; index++) {
            if (contract->inputs[index].name == NULL
                    && !abstract_push(vm, &stack,
                        (LeelAbstractValue){ contract->inputs[index].type, 0 })) {
                ok = false;
                break;
            }
        }
    }
    if (ok) ok = transfer_body(vm, &stack, contract, block, depth);
    if (ok && contract != NULL) {
        if (stack.count != contract->output_count) {
            ok = analysis_error(vm, "contract output count mismatch");
        } else {
            for (index = 0; index < stack.count; index++) {
                if (stack.values[index].type != contract->outputs[index]) {
                    ok = analysis_error(vm, "contract output type mismatch");
                    break;
                }
            }
        }
    }
    if (ok && inferred != NULL) {
        LeelAbstractValue *copy = NULL;
        if (stack.count > SIZE_MAX / sizeof(*copy)) {
            ok = leel_vm_set_diagnostic(vm, LEEL_ERROR_OUT_OF_MEMORY,
                                        "inferred effect is too large");
        } else if (stack.count != 0) {
            copy = (LeelAbstractValue *)malloc(stack.count * sizeof(*copy));
            if (copy == NULL) {
                ok = leel_vm_set_diagnostic(vm, LEEL_ERROR_OUT_OF_MEMORY,
                                            "unable to store inferred effect");
            } else {
                memcpy(copy, stack.values, stack.count * sizeof(*copy));
            }
        }
        if (ok) {
            inferred->values = copy;
            inferred->count = stack.count;
        }
    }
    free(stack.values);
    return ok;
}

bool leel_contract_validate_block(struct LeelVm *vm, struct LeelBlock *block,
                                  const LeelContract *contract)
{
    return contract != NULL && analyze_block(vm, block, contract, NULL, 0);
}

bool leel_contract_infer_block_effect(struct LeelVm *vm, struct LeelBlock *block,
                                      LeelAbstractEffect *out)
{
    if (out == NULL || out->values != NULL || out->count != 0) return false;
    return analyze_block(vm, block, NULL, out, 0);
}

void leel_contract_abstract_effect_clear(LeelAbstractEffect *effect)
{
    if (effect == NULL) return;
    free(effect->values);
    *effect = (LeelAbstractEffect){0};
}
