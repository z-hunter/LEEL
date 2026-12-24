#include "eval.h"

#include "contract.h"
#include "execute.h"
#include "lexer.h"
#include "primitives.h"
#include "storage.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    LeelToken *tokens;
    size_t count;
    size_t capacity;
} TokenList;

typedef struct {
    unsigned char *bytes;
    size_t length;
    size_t capacity;
} InputBuffer;

static void clear_tokens(TokenList *list)
{
    size_t index;

    for (index = 0; index < list->count; index++) {
        leel_token_clear(&list->tokens[index]);
    }
    free(list->tokens);
    *list = (TokenList){0};
}

static bool append_token(TokenList *list, LeelToken *token)
{
    void *grown;
    size_t capacity;

    if (list->count == SIZE_MAX
            || !leel_storage_reserve(list->tokens, list->capacity, list->count + 1,
                                     sizeof(*list->tokens), &grown, &capacity)) {
        return false;
    }
    list->tokens = (LeelToken *)grown;
    list->capacity = capacity;
    list->tokens[list->count++] = *token;
    *token = (LeelToken)LEEL_TOKEN_INIT;
    return true;
}

static bool supported_syntax(const LeelToken *token)
{
    return token->type == LEEL_TOKEN_NAME || token->type == LEEL_TOKEN_INTEGER
        || token->type == LEEL_TOKEN_STRING || token->type == LEEL_TOKEN_PLUS
        || token->type == LEEL_TOKEN_MINUS || token->type == LEEL_TOKEN_STAR
        || token->type == LEEL_TOKEN_SLASH || token->type == LEEL_TOKEN_DOT_S;
}

typedef struct BlockedName BlockedName;
struct BlockedName {
    const LeelToken *token;
    LeelBlock *owner;
    const BlockedName *parent;
};

typedef struct LocalScope LocalScope;
struct LocalScope {
    const LeelContract *contract;
    const LocalScope *parent;
};

typedef struct {
    LeelToken *tokens;
    size_t count;
    size_t position;
    LeelVm *vm;
    FILE *output;
} Parser;

static void fail_block_status(Parser *parser, const LeelToken *token,
                              LeelBlockStatus status);
static bool contract_input_index(const LocalScope *scope, const LeelToken *token,
                                 size_t *out);
static bool contract_input_exists(const LocalScope *scope, const LeelToken *token);
static bool forbidden_contract_input(const LocalScope *scope, const LeelToken *token,
                                     bool allow_current);

static bool token_is_name(const LeelToken *token, const char *name)
{
    size_t length = strlen(name);
    return token->type == LEEL_TOKEN_NAME && token->length == length
        && memcmp(token->source, name, length) == 0;
}

static bool same_name(const LeelToken *left, const LeelToken *right)
{
    return left->type == LEEL_TOKEN_NAME && right->type == LEEL_TOKEN_NAME
        && left->length == right->length && memcmp(left->source, right->source, left->length) == 0;
}

static LeelEvalStatus parser_error(Parser *parser, const LeelToken *token,
                                   LeelErrorCategory category, const char *message)
{
    if (token != NULL) {
        leel_vm_set_position(parser->vm, token->line, token->column);
        leel_vm_set_context(parser->vm, token->source, token->length);
    }
    leel_vm_set_diagnostic(parser->vm, category, message);
    return LEEL_EVAL_ERROR;
}

static LeelLexStatus incomplete_input(Parser *parser, const LeelToken *token,
                                      const char *message)
{
    (void)parser_error(parser, token, LEEL_ERROR_INVALID_ARGUMENT, message);
    return LEEL_LEX_INCOMPLETE;
}

static LeelEvalStatus unsupported_token(Parser *parser, const LeelToken *token)
{
    return parser_error(parser, token, LEEL_ERROR_INVALID_ARGUMENT,
                        "syntax is not implemented by this evaluator yet");
}

typedef enum {
    NAME_NOT_FOUND,
    NAME_FOUND,
    NAME_BLOCKED
} NameResolution;

static bool find_named_slot_span(LeelBlock *block, const LeelToken *name,
                                 LeelBlockSlotRef *slot)
{
    size_t index;
    for (index = 0; index < block->named_count; index++) {
        const char *stored = block->named[index].name;
        if (strlen(stored) == name->length
                && memcmp(stored, name->source, name->length) == 0) {
            if (slot != NULL) {
                *slot = (LeelBlockSlotRef){ LEEL_BLOCK_SLOT_NAMED, index, block->id };
            }
            return true;
        }
    }
    return false;
}

static NameResolution resolve_name(LeelBlock *scope, const LeelToken *name,
                                   const BlockedName *blocked,
                                   LeelBlock **owner, LeelBlockSlotRef *slot)
{
    LeelBlock *block;

    for (block = scope; block != NULL; block = block->owner) {
        LeelBlockSlotRef found;
        if (find_named_slot_span(block, name, &found)) {
            if (owner != NULL) {
                *owner = block;
            }
            if (slot != NULL) {
                *slot = found;
            }
            return NAME_FOUND;
        }
        for (const BlockedName *entry = blocked; entry != NULL; entry = entry->parent) {
            if (entry->owner == block && same_name(entry->token, name)) {
                return NAME_BLOCKED;
            }
        }
    }
    return NAME_NOT_FOUND;
}

typedef struct {
    LeelBlock *owner;
    LeelBlockSlotRef slot;
} ResolvedPath;

typedef struct {
    const LeelToken *operator;
    const LeelToken *component;
    size_t next;
    bool numeric;
} PathStep;

static bool path_step(Parser *parser, size_t position, PathStep *out, bool *has_step)
{
    const LeelToken *token;

    if (position >= parser->count) {
        *has_step = false;
        return true;
    }
    token = &parser->tokens[position];
    if (token->type == LEEL_TOKEN_DOT) {
        if (position + 1 >= parser->count
                || parser->tokens[position + 1].type != LEEL_TOKEN_NAME) {
            parser_error(parser, token, LEEL_ERROR_INVALID_ARGUMENT,
                         "expected a name after '.'");
            return false;
        }
        *out = (PathStep){ token, &parser->tokens[position + 1], position + 2, false };
        *has_step = true;
        return true;
    }
    if (token->type == LEEL_TOKEN_LBRACKET) {
        if (position + 2 >= parser->count
                || parser->tokens[position + 1].type != LEEL_TOKEN_INTEGER
                || parser->tokens[position + 2].type != LEEL_TOKEN_RBRACKET) {
            parser_error(parser, token, LEEL_ERROR_INVALID_ARGUMENT,
                         "expected a positive index and ']' in path");
            return false;
        }
        *out = (PathStep){ token, &parser->tokens[position + 1], position + 3, true };
        *has_step = true;
        return true;
    }
    *has_step = false;
    return true;
}

/* Path suffixes never search lexical parents; only the initial name does. */
static bool resolve_path(Parser *parser, LeelBlock *scope, const BlockedName *blocked,
                         size_t start, size_t *end, ResolvedPath *out)
{
    const LeelToken *first = &parser->tokens[start];
    LeelBlock *owner;
    LeelBlockSlotRef slot;
    NameResolution resolution;
    size_t position = start + 1;

    if (first->type != LEEL_TOKEN_NAME) {
        parser_error(parser, first, LEEL_ERROR_INVALID_ARGUMENT, "path must start with a name");
        return false;
    }
    resolution = resolve_name(scope, first, blocked, &owner, &slot);
    if (resolution == NAME_BLOCKED) {
        parser_error(parser, first, LEEL_ERROR_INVALID_ARGUMENT,
                     "definition cannot reference its own name");
        return false;
    }
    if (resolution != NAME_FOUND) {
        parser_error(parser, first, LEEL_ERROR_UNKNOWN_PRIMITIVE, "unknown name in path");
        return false;
    }
    while (position < parser->count) {
        PathStep step;
        bool has_step;
        LeelValue container = LEEL_VALUE_INIT;
        LeelBlock *next;
        LeelBlockStatus status;

        if (!path_step(parser, position, &step, &has_step)) return false;
        if (!has_step) break;
        status = leel_block_read(owner, slot, &container);
        if (status != LEEL_BLOCK_OK) {
            fail_block_status(parser, step.operator, status);
            return false;
        }
        if (container.type != LEEL_VALUE_BLOCK || !leel_block_is_alive(container.as.block)) {
            leel_value_clear(&container);
            parser_error(parser, step.operator, LEEL_ERROR_TYPE, "path component is not a Block");
            return false;
        }
        next = container.as.block;
        if (step.numeric) {
            int64_t index = step.component->integer;
            if (index <= 0 || (uint64_t)index > (uint64_t)SIZE_MAX) {
                leel_value_clear(&container);
                parser_error(parser, step.component, LEEL_ERROR_INVALID_ARGUMENT,
                             "path index must be a positive in-range integer");
                return false;
            }
            status = leel_block_find_numeric(next, (size_t)index, &slot);
        } else {
            status = find_named_slot_span(next, step.component, &slot)
                ? LEEL_BLOCK_OK : LEEL_BLOCK_NOT_FOUND;
        }
        if (status != LEEL_BLOCK_OK) {
            leel_value_clear(&container);
            fail_block_status(parser, step.numeric ? step.operator : step.component, status);
            return false;
        }
        owner = next;
        leel_value_clear(&container);
        position = step.next;
    }
    out->owner = owner;
    out->slot = slot;
    *end = position;
    return true;
}

static bool skip_path_syntax(Parser *parser, size_t *position)
{
    size_t cursor = *position;

    if (cursor >= parser->count || parser->tokens[cursor].type != LEEL_TOKEN_NAME) {
        parser_error(parser, cursor < parser->count ? &parser->tokens[cursor] : NULL,
                     LEEL_ERROR_INVALID_ARGUMENT, "path must start with a name");
        return false;
    }
    cursor++;
    while (cursor < parser->count) {
        PathStep step;
        bool has_step;
        if (!path_step(parser, cursor, &step, &has_step)) return false;
        if (!has_step) break;
        if (step.numeric && step.component->integer <= 0) {
            parser_error(parser, step.component, LEEL_ERROR_INVALID_ARGUMENT,
                         "path index must be positive");
            return false;
        }
        cursor = step.next;
    }
    *position = cursor;
    return true;
}

static bool own_name_exists(LeelBlock *block, const LeelToken *name)
{
    LeelBlockSlotRef slot;
    return find_named_slot_span(block, name, &slot);
}

static bool reserved_root_name(const LeelToken *name)
{
    static const char *const reserved[] = { "exit", "execute", "words", "see" };
    size_t index;
    size_t count;
    const LeelPrimitive *table = leel_primitive_table(&count);

    for (index = 0; index < sizeof(reserved) / sizeof(reserved[0]); index++) {
        if (token_is_name(name, reserved[index])) {
            return true;
        }
    }
    for (index = 0; index < count; index++) {
        if (strlen(table[index].name) == name->length
                && memcmp(table[index].name, name->source, name->length) == 0) {
            return true;
        }
    }
    return false;
}

static LeelLexStatus validate_block(Parser *parser, unsigned depth);
static LeelLexStatus validate_declaration(Parser *parser, unsigned depth);

static LeelLexStatus validate_body_item(Parser *parser, bool in_block, unsigned depth)
{
    LeelToken *token = &parser->tokens[parser->position];

    if (token->type == LEEL_TOKEN_LBRACE) {
        return validate_block(parser, depth + 1);
    }
    if (token->type == LEEL_TOKEN_QUOTE || token->type == LEEL_TOKEN_ARROW) {
        parser->position++;
        if (!skip_path_syntax(parser, &parser->position)) {
            return LEEL_LEX_ERROR;
        }
        return LEEL_LEX_TOKEN;
    }
    if (token->type == LEEL_TOKEN_NAME) {
        if (!skip_path_syntax(parser, &parser->position)) {
            return LEEL_LEX_ERROR;
        }
        return LEEL_LEX_TOKEN;
    }
    if (supported_syntax(token)) {
        if (in_block && token_is_name(token, "exit")) {
            parser_error(parser, token, LEEL_ERROR_INVALID_ARGUMENT,
                         "exit is not allowed inside a Block");
            return LEEL_LEX_ERROR;
        }
        parser->position++;
        return LEEL_LEX_TOKEN;
    }
    unsupported_token(parser, token);
    return LEEL_LEX_ERROR;
}

static LeelLexStatus validate_block(Parser *parser, unsigned depth)
{
    const LeelToken *opening = &parser->tokens[parser->position];

    if (depth > 64) {
        parser_error(parser, &parser->tokens[parser->position], LEEL_ERROR_INVALID_ARGUMENT,
                     "Block nesting limit exceeded");
        return LEEL_LEX_ERROR;
    }
    parser->position++;
    while (parser->position < parser->count) {
        LeelToken *token = &parser->tokens[parser->position];
        LeelLexStatus status;

        if (token->type == LEEL_TOKEN_RBRACE) {
            parser->position++;
            return LEEL_LEX_TOKEN;
        }
        if (token->type == LEEL_TOKEN_NAME && parser->position + 1 < parser->count
                && parser->tokens[parser->position + 1].type == LEEL_TOKEN_COLON) {
            status = validate_declaration(parser, depth);
            if (status != LEEL_LEX_TOKEN) {
                return status;
            }
            continue;
        }
        status = validate_body_item(parser, true, depth);
        if (status != LEEL_LEX_TOKEN) {
            return status;
        }
    }
    return incomplete_input(parser, opening, "unclosed Block; expected '}'");
}

static LeelLexStatus validate_declaration(Parser *parser, unsigned depth)
{
    const LeelToken *declaration = &parser->tokens[parser->position];
    size_t rhs_count = 0;

    parser->position += 2;
    if (parser->position < parser->count
            && parser->tokens[parser->position].type == LEEL_TOKEN_LPAREN) {
        LeelContract shape = LEEL_CONTRACT_INIT;
        LeelContractError error = {0};
        size_t body;
        LeelContractParseStatus parsed = leel_contract_parse(parser->tokens, parser->count,
                                                              parser->position, &body,
                                                              &shape, &error);
        if (parsed == LEEL_CONTRACT_PARSE_INCOMPLETE) {
            leel_contract_clear(&shape);
            return incomplete_input(parser, declaration, "incomplete contract definition");
        }
        if (parsed == LEEL_CONTRACT_PARSE_ERROR) {
            const LeelToken *at = error.line != 0 && error.token_index < parser->count
                ? &parser->tokens[error.token_index] : NULL;
            parser_error(parser, at, error.out_of_memory ? LEEL_ERROR_OUT_OF_MEMORY
                                                          : LEEL_ERROR_INVALID_ARGUMENT,
                         error.message != NULL ? error.message : "invalid contract shape");
            leel_contract_clear(&shape);
            return LEEL_LEX_ERROR;
        }
        leel_contract_clear(&shape);
        if (body >= parser->count) {
            return incomplete_input(parser, declaration,
                                    "contract definition is missing its Block body");
        }
        if (parser->tokens[body].type != LEEL_TOKEN_LBRACE) {
            parser_error(parser, &parser->tokens[body], LEEL_ERROR_INVALID_ARGUMENT,
                         "contract definition requires exactly one Block body");
            return LEEL_LEX_ERROR;
        }
        parser->position = body;
        if (validate_block(parser, depth + 1) != LEEL_LEX_TOKEN) {
            return parser->position >= parser->count ? LEEL_LEX_INCOMPLETE : LEEL_LEX_ERROR;
        }
        if (parser->position >= parser->count) {
            return incomplete_input(parser, declaration,
                                    "contract definition is missing its semicolon");
        }
        if (parser->tokens[parser->position].type != LEEL_TOKEN_SEMICOLON) {
            parser_error(parser, &parser->tokens[parser->position], LEEL_ERROR_INVALID_ARGUMENT,
                         "contract definition must end after its Block body");
            return LEEL_LEX_ERROR;
        }
        parser->position++;
        return LEEL_LEX_TOKEN;
    }
    while (parser->position < parser->count) {
        LeelToken *token = &parser->tokens[parser->position];
        LeelLexStatus status;

        if (token->type == LEEL_TOKEN_SEMICOLON) {
            if (rhs_count == 0) {
                parser_error(parser, token, LEEL_ERROR_INVALID_ARGUMENT,
                             "definition requires a right-hand value");
                return LEEL_LEX_ERROR;
            }
            parser->position++;
            return LEEL_LEX_TOKEN;
        }
        if (token->type == LEEL_TOKEN_RBRACE) {
            parser_error(parser, token, LEEL_ERROR_INVALID_ARGUMENT,
                         "definition is missing its semicolon");
            return LEEL_LEX_ERROR;
        }
        status = validate_body_item(parser, false, depth);
        if (status != LEEL_LEX_TOKEN) {
            return status;
        }
        rhs_count++;
    }
    return incomplete_input(parser, declaration, "definition is missing its semicolon");
}

static LeelEvalStatus validate_unit(Parser *parser)
{
    while (parser->position < parser->count) {
        LeelToken *token = &parser->tokens[parser->position];
        LeelLexStatus status;

        if (token->type == LEEL_TOKEN_NAME && parser->position + 1 < parser->count
                && parser->tokens[parser->position + 1].type == LEEL_TOKEN_COLON) {
            status = validate_declaration(parser, 0);
        } else if (token->type == LEEL_TOKEN_RBRACE) {
            parser_error(parser, token, LEEL_ERROR_INVALID_ARGUMENT,
                         "unexpected closing brace '}'");
            return LEEL_EVAL_ERROR;
        } else if (token->type == LEEL_TOKEN_LBRACE) {
            status = validate_block(parser, 1);
        } else {
            status = validate_body_item(parser, false, 0);
        }
        if (status == LEEL_LEX_ERROR) {
            return LEEL_EVAL_ERROR;
        }
        if (status == LEEL_LEX_INCOMPLETE) {
            return LEEL_EVAL_INCOMPLETE;
        }
    }
    return LEEL_EVAL_OK;
}

static const LeelPrimitive *primitive_token(const LeelToken *token)
{
    const LeelPrimitive *table;
    size_t count;
    size_t index;

    table = leel_primitive_table(&count);
    for (index = 0; index < count; index++) {
        size_t length = strlen(table[index].name);
        if (length == token->length && memcmp(table[index].name, token->source, length) == 0) {
            return &table[index];
        }
    }
    return NULL;
}

static bool pure_primitive(const LeelPrimitive *primitive)
{
    return primitive != NULL && (strcmp(primitive->name, "dup") == 0
        || strcmp(primitive->name, "drop") == 0 || strcmp(primitive->name, "swap") == 0
        || strcmp(primitive->name, "+") == 0 || strcmp(primitive->name, "-") == 0
        || strcmp(primitive->name, "*") == 0 || strcmp(primitive->name, "/") == 0);
}

static bool push_token_value(Parser *parser, const LeelToken *token)
{
    if (token->type == LEEL_TOKEN_INTEGER) {
        LeelValue value = leel_value_int(token->integer);
        return leel_vm_push(parser->vm, &value);
    }
    return leel_vm_push(parser->vm, &token->string);
}

static LeelBlockStatus build_block(Parser *parser, LeelBlock *owner,
                                   const BlockedName *blocked, unsigned depth,
                                   const LocalScope *locals, bool allow_locals,
                                   LeelValue *out);

static void fail_block_status(Parser *parser, const LeelToken *token,
                              LeelBlockStatus status)
{
    const char *message = status == LEEL_BLOCK_DUPLICATE_NAME ? "duplicate definition"
        : status == LEEL_BLOCK_CROSS_OWNER ? "Block alias must have the same owner"
        : status == LEEL_BLOCK_OWNERSHIP_CYCLE ? "Block ownership cycle"
        : status == LEEL_BLOCK_INVALIDATED ? "Block is invalid"
        : status == LEEL_BLOCK_NOT_FOUND ? "unknown name in path"
        : status == LEEL_BLOCK_OUT_OF_RANGE ? "path index is out of range"
        : status == LEEL_BLOCK_READ_ONLY ? "numeric code is immutable"
        : status == LEEL_BLOCK_TYPE_MISMATCH ? "write requires the existing scalar type"
        : "unable to build Block";
    LeelErrorCategory category = status == LEEL_BLOCK_OUT_OF_MEMORY ? LEEL_ERROR_OUT_OF_MEMORY
        : status == LEEL_BLOCK_TYPE_MISMATCH ? LEEL_ERROR_TYPE : LEEL_ERROR_INVALID_ARGUMENT;

    leel_vm_set_position(parser->vm, token->line, token->column);
    leel_vm_set_context(parser->vm, token->source, token->length);
    leel_vm_set_diagnostic(parser->vm, category, message);
}

static bool read_path_value(Parser *parser, LeelBlock *scope, const BlockedName *blocked,
                            size_t start, size_t *end, bool reference, LeelValue *out)
{
    ResolvedPath path;
    LeelBlockStatus status;

    if (reference && start < parser->count
            && parser->tokens[start].type == LEEL_TOKEN_NAME
            && (start + 1 == parser->count
                || (parser->tokens[start + 1].type != LEEL_TOKEN_DOT
                    && parser->tokens[start + 1].type != LEEL_TOKEN_LBRACKET))) {
        LeelBlock *ignored_owner;
        LeelBlockSlotRef ignored_slot;
        NameResolution resolution = resolve_name(scope, &parser->tokens[start], blocked,
                                                 &ignored_owner, &ignored_slot);
        if (resolution == NAME_NOT_FOUND) {
            const LeelPrimitive *primitive = primitive_token(&parser->tokens[start]);
            if (primitive != NULL) {
                *out = leel_value_primitive_code(
                    (size_t)(primitive - leel_primitive_table(NULL)));
                *end = start + 1;
                return true;
            }
        }
    }

    if (!resolve_path(parser, scope, blocked, start, end, &path)) {
        return false;
    }
    status = leel_block_read(path.owner, path.slot, out);
    if (status != LEEL_BLOCK_OK) {
        fail_block_status(parser, &parser->tokens[start], status);
        return false;
    }
    if (reference && out->type != LEEL_VALUE_BLOCK && out->type != LEEL_VALUE_CODE) {
        leel_value_clear(out);
        parser_error(parser, &parser->tokens[start], LEEL_ERROR_TYPE,
                     "apostrophe can reference only a Block or Code");
        return false;
    }
    return true;
}

static bool eval_rhs(Parser *parser, LeelBlock *owner, const BlockedName *blocked,
                     size_t start, size_t end, unsigned depth, bool nested,
                     const LocalScope *locals,
                     LeelValue *result)
{
    size_t initial_size = parser->vm->size;
    size_t previous_base;
    size_t index = start;
    LeelDiagnostic saved = {0};
    bool ok = true;

    if (!leel_vm_enter_frame(parser->vm, 0, &previous_base)) {
        return false;
    }
    while (index < end && ok) {
        LeelToken *token = &parser->tokens[index];
        const LeelPrimitive *primitive;

        leel_vm_set_position(parser->vm, token->line, token->column);
        if (token->type == LEEL_TOKEN_LBRACE) {
            LeelValue block = LEEL_VALUE_INIT;
            parser->position = index;
            if (build_block(parser, owner, blocked, depth + 1, locals, false,
                            &block) != LEEL_BLOCK_OK) {
                ok = false;
                break;
            }
            index = parser->position;
            ok = leel_vm_push(parser->vm, &block);
            leel_value_clear(&block);
            continue;
        }
        if (token->type == LEEL_TOKEN_QUOTE) {
            LeelValue value = LEEL_VALUE_INIT;
            size_t path_end;
            LeelBlock *ignored_owner;
            LeelBlockSlotRef ignored_slot;
            bool has_suffix = index + 2 < parser->count
                && (parser->tokens[index + 2].type == LEEL_TOKEN_DOT
                    || parser->tokens[index + 2].type == LEEL_TOKEN_LBRACKET);
            if (index + 1 < parser->count
                    && contract_input_exists(locals, &parser->tokens[index + 1])
                    && resolve_name(owner, &parser->tokens[index + 1], blocked,
                                    &ignored_owner, &ignored_slot) == NAME_NOT_FOUND
                    && (has_suffix || primitive_token(&parser->tokens[index + 1]) == NULL)) {
                parser_error(parser, &parser->tokens[index + 1], LEEL_ERROR_INVALID_ARGUMENT,
                             "named contract input is unavailable during Block construction");
                ok = false;
                break;
            }
            if (!read_path_value(parser, owner, blocked, index + 1, &path_end, true, &value)) {
                ok = false;
                break;
            }
            ok = leel_vm_push(parser->vm, &value);
            leel_value_clear(&value);
            index = path_end;
            continue;
        }
        if (token->type == LEEL_TOKEN_INTEGER || token->type == LEEL_TOKEN_STRING) {
            ok = push_token_value(parser, token);
            index++;
            continue;
        }
        if (token->type == LEEL_TOKEN_NAME) {
            if (index + 1 < parser->count
                    && (parser->tokens[index + 1].type == LEEL_TOKEN_DOT
                        || parser->tokens[index + 1].type == LEEL_TOKEN_LBRACKET)) {
                LeelValue value = LEEL_VALUE_INIT;
                size_t path_end;
                LeelBlock *ignored_owner;
                LeelBlockSlotRef ignored_slot;
                if (contract_input_exists(locals, token)
                        && resolve_name(owner, token, blocked, &ignored_owner,
                                        &ignored_slot) == NAME_NOT_FOUND) {
                    parser_error(parser, token, LEEL_ERROR_INVALID_ARGUMENT,
                                 "named contract input is unavailable during Block construction");
                    ok = false;
                    break;
                }
                if (!read_path_value(parser, owner, blocked, index, &path_end, false, &value)) {
                    ok = false;
                    break;
                }
                ok = leel_vm_push(parser->vm, &value);
                leel_value_clear(&value);
                index = path_end;
                continue;
            }
            LeelBlock *target;
            LeelBlockSlotRef slot;
            LeelValue value = LEEL_VALUE_INIT;
            NameResolution resolution;

            resolution = resolve_name(owner, token, blocked, &target, &slot);
            if (resolution == NAME_BLOCKED) {
                parser_error(parser, token, LEEL_ERROR_INVALID_ARGUMENT,
                             "definition cannot reference its own name");
                ok = false;
                break;
            }
            if (resolution == NAME_NOT_FOUND && contract_input_exists(locals, token)
                    && primitive_token(token) == NULL) {
                parser_error(parser, token, LEEL_ERROR_INVALID_ARGUMENT,
                             "named contract input is unavailable during Block construction");
                ok = false;
                break;
            }
            if (token_is_name(token, "exit")) {
                parser_error(parser, token, LEEL_ERROR_INVALID_ARGUMENT,
                             "exit is not allowed in a definition right-hand side");
                ok = false;
                break;
            }
            if (resolution == NAME_FOUND) {
                LeelBlockStatus status = leel_block_read(target, slot, &value);
                if (status != LEEL_BLOCK_OK) {
                    fail_block_status(parser, token, status);
                    ok = false;
                    break;
                }
                if (value.type == LEEL_VALUE_CODE || value.type == LEEL_VALUE_NONE) {
                    leel_value_clear(&value);
                    parser_error(parser, token, LEEL_ERROR_TYPE,
                                 "right-hand side requires a known value");
                    ok = false;
                    break;
                }
                if (value.type == LEEL_VALUE_BLOCK && value.as.block->has_contract) {
                    if (nested) {
                        leel_value_clear(&value);
                        parser_error(parser, token, LEEL_ERROR_INVALID_ARGUMENT,
                                     "contracted calls are not allowed in nested definitions");
                        ok = false;
                        break;
                    }
                    if (!leel_execute_block(parser->vm, value.as.block, parser->output)) {
                        leel_value_clear(&value);
                        ok = false;
                        break;
                    }
                    leel_value_clear(&value);
                    index++;
                    continue;
                }
                ok = leel_vm_push(parser->vm, &value);
                leel_value_clear(&value);
                index++;
                continue;
            }
        }
        primitive = primitive_token(token);
        if (primitive == NULL || (nested && !pure_primitive(primitive))) {
            parser_error(parser, token,
                         primitive != NULL ? LEEL_ERROR_INVALID_ARGUMENT : LEEL_ERROR_UNKNOWN_PRIMITIVE,
                         primitive != NULL ? "side effects are not allowed in a definition right-hand side"
                                           : "unknown name");
            ok = false;
            break;
        }
        ok = leel_primitive_execute(parser->vm, primitive->name, parser->output);
        index++;
    }
    if (ok && parser->vm->size != initial_size + 1) {
        const LeelToken *token = start < end ? &parser->tokens[start] : NULL;
        parser_error(parser, token, LEEL_ERROR_TYPE,
                     "definition right-hand side must produce exactly one value");
        ok = false;
    }
    if (ok) {
        ok = leel_vm_pop(parser->vm, result);
    }
    if (!ok) {
        const LeelDiagnostic *diagnostic = leel_vm_diagnostic(parser->vm);
        if (diagnostic != NULL) {
            saved = *diagnostic;
        }
        while (parser->vm->size > initial_size) {
            leel_value_clear(&parser->vm->values[--parser->vm->size]);
        }
    }
    if (!leel_vm_leave_frame(parser->vm, previous_base)) {
        ok = false;
    }
    if (!ok && saved.category != LEEL_ERROR_NONE) {
        leel_vm_set_position(parser->vm, saved.line, saved.column);
        leel_vm_set_diagnostic(parser->vm, saved.category, saved.message);
    }
    return ok;
}

static bool publish_definition(Parser *parser, LeelBlock *owner, const LeelToken *name,
                               LeelValue *result)
{
    char *copy;
    LeelBlockStatus status;

    if (name->length == SIZE_MAX) {
        leel_value_clear(result);
        leel_vm_set_diagnostic(parser->vm, LEEL_ERROR_OUT_OF_MEMORY,
                               "definition name too large");
        return false;
    }
    copy = (char *)malloc(name->length + 1);
    if (copy == NULL) {
        leel_value_clear(result);
        leel_vm_set_diagnostic(parser->vm, LEEL_ERROR_OUT_OF_MEMORY,
                               "unable to store definition name");
        return false;
    }
    memcpy(copy, name->source, name->length);
    copy[name->length] = 0;
    status = leel_block_define(owner, copy, result);
    free(copy);
    leel_value_clear(result);
    if (status != LEEL_BLOCK_OK) {
        fail_block_status(parser, name, status);
        return false;
    }
    return true;
}

static bool eval_declaration(Parser *parser, LeelBlock *owner,
                             const BlockedName *blocked, unsigned depth,
                             const LocalScope *locals)
{
    LeelToken *name = &parser->tokens[parser->position];
    BlockedName pending = { name, owner, blocked };
    LeelValue result = LEEL_VALUE_INIT;
    size_t start = parser->position + 2;
    size_t end = start;
    unsigned braces = 0;

    if (owner == &parser->vm->root && reserved_root_name(name)) {
        parser_error(parser, name, LEEL_ERROR_INVALID_ARGUMENT,
                     "built-in names and exit are reserved in Root");
        return false;
    }
    if (own_name_exists(owner, name)) {
        parser_error(parser, name, LEEL_ERROR_INVALID_ARGUMENT, "duplicate definition");
        return false;
    }
    if (start < parser->count && parser->tokens[start].type == LEEL_TOKEN_LPAREN) {
        LeelContract shape = LEEL_CONTRACT_INIT;
        size_t body;
        if (leel_contract_parse(parser->tokens, parser->count, start, &body,
                                &shape, NULL) != LEEL_CONTRACT_PARSE_OK) {
            leel_contract_clear(&shape);
            parser_error(parser, name, LEEL_ERROR_INVALID_ARGUMENT, "invalid contract shape");
            return false;
        }
        if (body >= parser->count || parser->tokens[body].type != LEEL_TOKEN_LBRACE) {
            leel_contract_clear(&shape);
            parser_error(parser, name, LEEL_ERROR_INVALID_ARGUMENT,
                         "contract definition requires one Block body");
            return false;
        }
        parser->position = body;
        {
            LocalScope contract_scope = { &shape, locals };
            if (build_block(parser, owner, &pending, depth + 1, &contract_scope, true,
                        &result) != LEEL_BLOCK_OK) {
                leel_contract_clear(&shape);
                leel_value_clear(&result);
                return false;
            }
        }
        leel_vm_set_position(parser->vm, name->line, name->column);
        leel_vm_set_context(parser->vm, name->source, name->length);
        if (!leel_contract_validate_block(parser->vm, result.as.block, &shape)) {
            leel_contract_clear(&shape);
            leel_value_clear(&result);
            return false;
        }
        if (leel_block_set_contract(result.as.block, &shape) != LEEL_BLOCK_OK) {
            leel_contract_clear(&shape);
            leel_value_clear(&result);
            parser_error(parser, name, LEEL_ERROR_INVALID_ARGUMENT,
                         "unable to attach validated contract");
            return false;
        }
        if (parser->position >= parser->count
                || parser->tokens[parser->position].type != LEEL_TOKEN_SEMICOLON) {
            leel_value_clear(&result);
            parser_error(parser, name, LEEL_ERROR_INVALID_ARGUMENT,
                         "contract definition must end after its Block body");
            return false;
        }
        if (!publish_definition(parser, owner, name, &result)) {
            return false;
        }
        parser->position++;
        return true;
    }
    while (end < parser->count) {
        LeelTokenType type = parser->tokens[end].type;
        if (type == LEEL_TOKEN_LBRACE) {
            braces++;
        } else if (type == LEEL_TOKEN_RBRACE) {
            braces--;
        } else if (type == LEEL_TOKEN_SEMICOLON && braces == 0) {
            break;
        }
        end++;
    }
    if (end == parser->count) {
        parser_error(parser, name, LEEL_ERROR_INVALID_ARGUMENT, "definition has no semicolon");
        return false;
    }
    if (!eval_rhs(parser, owner, &pending, start, end, depth,
                  owner != &parser->vm->root, locals, &result)) {
        return false;
    }
    if (!publish_definition(parser, owner, name, &result)) {
        return false;
    }
    parser->position = end + 1;
    return true;
}

static LeelBlockStatus append_value(LeelBlock *block, LeelValue *value)
{
    LeelBlockStatus status = leel_block_append(block, value);
    leel_value_clear(value);
    return status;
}

static bool contract_input_index(const LocalScope *scope, const LeelToken *token,
                                 size_t *out)
{
    size_t index;
    if (scope == NULL || scope->contract == NULL || token == NULL) return false;
    for (index = 0; index < scope->contract->input_count; index++) {
        const char *name = scope->contract->inputs[index].name;
        if (name != NULL && strlen(name) == token->length
                && memcmp(name, token->source, token->length) == 0) {
            if (out != NULL) *out = index;
            return true;
        }
    }
    return false;
}

static bool contract_input_exists(const LocalScope *scope, const LeelToken *token)
{
    for (; scope != NULL; scope = scope->parent) {
        if (contract_input_index(scope, token, NULL)) return true;
    }
    return false;
}

static bool forbidden_contract_input(const LocalScope *scope, const LeelToken *token,
                                     bool allow_current)
{
    return contract_input_exists(allow_current && scope != NULL ? scope->parent : scope, token);
}

static bool compile_block_name(Parser *parser, LeelBlock *block,
                               const BlockedName *blocked, const LeelToken *token,
                               const LocalScope *locals, bool allow_locals)
{
    LeelBlock *target;
    LeelBlockSlotRef slot;
    const LeelPrimitive *primitive;
    LeelValue code;
    LeelBlockStatus status;
    NameResolution resolution;
    size_t local_index;

    if (token_is_name(token, "execute")) {
        code = leel_value_execute_code();
        status = leel_block_append(block, &code);
        if (status != LEEL_BLOCK_OK) {
            fail_block_status(parser, token, status);
            return false;
        }
        return true;
    }
    if (token_is_name(token, "exit")) {
        parser_error(parser, token, LEEL_ERROR_INVALID_ARGUMENT, "exit is not allowed inside a Block");
        return false;
    }
    if (allow_locals && contract_input_index(locals, token, &local_index)) {
        code = leel_value_local_code(local_index);
        status = leel_block_append(block, &code);
        if (status != LEEL_BLOCK_OK) {
            fail_block_status(parser, token, status);
            return false;
        }
        return true;
    }
    resolution = resolve_name(block, token, blocked, &target, &slot);
    if (resolution == NAME_BLOCKED) {
        parser_error(parser, token, LEEL_ERROR_INVALID_ARGUMENT,
                     "definition cannot reference its own name");
        return false;
    }
    if (resolution == NAME_FOUND) {
        LeelValue value = LEEL_VALUE_INIT;
        status = leel_block_read(target, slot, &value);
        if (status != LEEL_BLOCK_OK) {
            fail_block_status(parser, token, status);
            return false;
        }
        code = value.type == LEEL_VALUE_BLOCK && value.as.block != NULL
                && value.as.block->has_contract
            ? leel_value_slot_operation_code(LEEL_CODE_CALL_SLOT, slot.owner_id,
                                             (uint8_t)slot.kind, slot.index)
            : leel_value_slot_code(slot.owner_id, (uint8_t)slot.kind, slot.index);
        leel_value_clear(&value);
    } else {
        primitive = primitive_token(token);
        if (primitive == NULL) {
            parser_error(parser, token, LEEL_ERROR_UNKNOWN_PRIMITIVE,
                         forbidden_contract_input(locals, token, allow_locals)
                             ? "nested Block cannot capture a named contract input"
                             : "unknown name in Block body");
            return false;
        }
        code = leel_value_primitive_code((size_t)(primitive - leel_primitive_table(NULL)));
    }
    status = leel_block_append(block, &code);
    if (status != LEEL_BLOCK_OK) {
        fail_block_status(parser, token, status);
        return false;
    }
    return true;
}

static bool compile_path_instruction(Parser *parser, LeelBlock *block,
                                     const BlockedName *blocked, size_t start,
                                     LeelCodeOp opcode, const LocalScope *locals,
                                     bool allow_locals, size_t *end)
{
    ResolvedPath path;
    LeelValue target = LEEL_VALUE_INIT;
    LeelBlockStatus status;
    LeelValue code;
    size_t local_index;

    if (opcode == LEEL_CODE_REF_SLOT && start < parser->count
            && parser->tokens[start].type == LEEL_TOKEN_NAME
            && (start + 1 == parser->count
                || (parser->tokens[start + 1].type != LEEL_TOKEN_DOT
                    && parser->tokens[start + 1].type != LEEL_TOKEN_LBRACKET))) {
        if (allow_locals && contract_input_index(locals, &parser->tokens[start], &local_index)) {
            LeelValueType local_type = locals->contract->inputs[local_index].type;
            if (local_type != LEEL_VALUE_BLOCK && local_type != LEEL_VALUE_CODE) {
                parser_error(parser, &parser->tokens[start], LEEL_ERROR_TYPE,
                             "apostrophe can reference only a Block or Code");
                return false;
            }
            code = leel_value_local_code(local_index);
            status = leel_block_append(block, &code);
            if (status != LEEL_BLOCK_OK) {
                fail_block_status(parser, &parser->tokens[start], status);
                return false;
            }
            *end = start + 1;
            return true;
        }
        LeelBlock *ignored_owner;
        LeelBlockSlotRef ignored_slot;
        NameResolution resolution = resolve_name(block, &parser->tokens[start], blocked,
                                                 &ignored_owner, &ignored_slot);
        if (resolution == NAME_NOT_FOUND) {
            const LeelPrimitive *primitive = primitive_token(&parser->tokens[start]);
            if (primitive != NULL) {
                code = leel_value_primitive_reference_code(
                    (size_t)(primitive - leel_primitive_table(NULL)));
                status = leel_block_append(block, &code);
                if (status != LEEL_BLOCK_OK) {
                    fail_block_status(parser, &parser->tokens[start], status);
                    return false;
                }
                *end = start + 1;
                return true;
            }
            if (forbidden_contract_input(locals, &parser->tokens[start], allow_locals)) {
                parser_error(parser, &parser->tokens[start], LEEL_ERROR_INVALID_ARGUMENT,
                             "nested Block cannot capture a named contract input");
                return false;
            }
        }
    }
    if (start < parser->count && parser->tokens[start].type == LEEL_TOKEN_NAME
            && allow_locals && contract_input_index(locals, &parser->tokens[start], NULL)) {
        parser_error(parser, &parser->tokens[start], LEEL_ERROR_INVALID_ARGUMENT,
                     "path through a dynamic named input cannot be statically resolved");
        return false;
    }
    if (start < parser->count && parser->tokens[start].type == LEEL_TOKEN_NAME
            && forbidden_contract_input(locals, &parser->tokens[start], allow_locals)) {
        LeelBlock *ignored_owner;
        LeelBlockSlotRef ignored_slot;
        if (resolve_name(block, &parser->tokens[start], blocked,
                         &ignored_owner, &ignored_slot) == NAME_NOT_FOUND) {
            parser_error(parser, &parser->tokens[start], LEEL_ERROR_INVALID_ARGUMENT,
                         "nested Block cannot capture a named contract input");
            return false;
        }
    }
    if (!resolve_path(parser, block, blocked, start, end, &path)) {
        return false;
    }
    status = leel_block_read(path.owner, path.slot, &target);
    if (status != LEEL_BLOCK_OK) {
        fail_block_status(parser, &parser->tokens[start], status);
        return false;
    }
    if (opcode == LEEL_CODE_REF_SLOT
            && target.type != LEEL_VALUE_BLOCK && target.type != LEEL_VALUE_CODE) {
        leel_value_clear(&target);
        parser_error(parser, &parser->tokens[start], LEEL_ERROR_TYPE,
                     "apostrophe can reference only a Block or Code");
        return false;
    }
    if (opcode == LEEL_CODE_WRITE_SLOT) {
        if (target.type != LEEL_VALUE_INT && target.type != LEEL_VALUE_STRING) {
            leel_value_clear(&target);
            parser_error(parser, &parser->tokens[start], LEEL_ERROR_TYPE,
                         "write target must be an existing int or string slot");
            return false;
        }
        if (path.slot.kind == LEEL_BLOCK_SLOT_NUMERIC && path.owner->numeric_code_sealed) {
            leel_value_clear(&target);
            parser_error(parser, &parser->tokens[start], LEEL_ERROR_INVALID_ARGUMENT,
                         "numeric code is immutable");
            return false;
        }
    }
    leel_value_clear(&target);
    code = leel_value_slot_operation_code(opcode, path.slot.owner_id,
                                          (uint8_t)path.slot.kind, path.slot.index);
    status = leel_block_append(block, &code);
    if (status != LEEL_BLOCK_OK) {
        fail_block_status(parser, &parser->tokens[start], status);
        return false;
    }
    return true;
}

static LeelBlockStatus build_block(Parser *parser, LeelBlock *owner,
                                   const BlockedName *blocked, unsigned depth,
                                   const LocalScope *locals, bool allow_locals,
                                   LeelValue *out)
{
    LeelValue block_value = LEEL_VALUE_INIT;
    LeelBlockStatus status;

    if (depth > 64) {
        parser_error(parser, &parser->tokens[parser->position], LEEL_ERROR_INVALID_ARGUMENT,
                     "Block nesting limit exceeded");
        return LEEL_BLOCK_INVALID_ARGUMENT;
    }
    if (parser->tokens[parser->position].type != LEEL_TOKEN_LBRACE) {
        parser_error(parser, &parser->tokens[parser->position], LEEL_ERROR_INVALID_ARGUMENT,
                     "expected Block opener");
        return LEEL_BLOCK_INVALID_ARGUMENT;
    }
    status = leel_block_create_child(owner, &block_value);
    if (status != LEEL_BLOCK_OK) {
        fail_block_status(parser, &parser->tokens[parser->position], status);
        return status;
    }
    parser->position++;
    while (parser->position < parser->count
            && parser->tokens[parser->position].type != LEEL_TOKEN_RBRACE) {
        LeelToken *token = &parser->tokens[parser->position];
        if (token->type == LEEL_TOKEN_NAME && parser->position + 1 < parser->count
                && parser->tokens[parser->position + 1].type == LEEL_TOKEN_COLON) {
            if (!eval_declaration(parser, block_value.as.block, blocked, depth, locals)) {
                leel_value_clear(&block_value);
                return LEEL_BLOCK_INVALID_ARGUMENT;
            }
            continue;
        }
        if (token->type == LEEL_TOKEN_QUOTE || token->type == LEEL_TOKEN_ARROW) {
            LeelCodeOp opcode = token->type == LEEL_TOKEN_QUOTE
                ? LEEL_CODE_REF_SLOT : LEEL_CODE_WRITE_SLOT;
            size_t end;
            parser->position++;
            if (!compile_path_instruction(parser, block_value.as.block, blocked,
                                          parser->position, opcode, locals, allow_locals, &end)) {
                leel_value_clear(&block_value);
                return LEEL_BLOCK_INVALID_ARGUMENT;
            }
            parser->position = end;
            continue;
        }
        if (token->type == LEEL_TOKEN_LBRACE) {
            LeelValue child = LEEL_VALUE_INIT;
            status = build_block(parser, block_value.as.block, blocked, depth + 1,
                                 locals, false, &child);
            if (status != LEEL_BLOCK_OK) {
                leel_value_clear(&block_value);
                return status;
            }
            status = append_value(block_value.as.block, &child);
            if (status != LEEL_BLOCK_OK) {
                leel_value_clear(&block_value);
                fail_block_status(parser, token, status);
                return LEEL_BLOCK_INVALID_ARGUMENT;
            }
            continue;
        }
        if (token->type == LEEL_TOKEN_INTEGER || token->type == LEEL_TOKEN_STRING) {
            LeelValue value = token->type == LEEL_TOKEN_INTEGER
                ? leel_value_int(token->integer) : token->string;
            status = leel_block_append(block_value.as.block, &value);
            if (status != LEEL_BLOCK_OK) {
                leel_value_clear(&block_value);
                fail_block_status(parser, token, status);
                return LEEL_BLOCK_INVALID_ARGUMENT;
            }
            parser->position++;
            continue;
        }
        if (token->type == LEEL_TOKEN_NAME) {
            if (parser->position + 1 < parser->count
                    && (parser->tokens[parser->position + 1].type == LEEL_TOKEN_DOT
                        || parser->tokens[parser->position + 1].type == LEEL_TOKEN_LBRACKET)) {
                size_t end;
                if (!compile_path_instruction(parser, block_value.as.block, blocked,
                                              parser->position, LEEL_CODE_READ_SLOT,
                                              locals, allow_locals, &end)) {
                    leel_value_clear(&block_value);
                    return LEEL_BLOCK_INVALID_ARGUMENT;
                }
                parser->position = end;
                continue;
            }
            if (!compile_block_name(parser, block_value.as.block, blocked, token,
                                    locals, allow_locals)) {
                leel_value_clear(&block_value);
                return LEEL_BLOCK_INVALID_ARGUMENT;
            }
            parser->position++;
            continue;
        }
        if (token->type == LEEL_TOKEN_PLUS || token->type == LEEL_TOKEN_MINUS
                || token->type == LEEL_TOKEN_STAR || token->type == LEEL_TOKEN_SLASH
                || token->type == LEEL_TOKEN_DOT_S) {
            if (!compile_block_name(parser, block_value.as.block, blocked, token,
                                    locals, allow_locals)) {
                leel_value_clear(&block_value);
                return LEEL_BLOCK_INVALID_ARGUMENT;
            }
            parser->position++;
            continue;
        }
        unsupported_token(parser, token);
        leel_value_clear(&block_value);
        return LEEL_BLOCK_INVALID_ARGUMENT;
    }
    if (parser->position >= parser->count) {
        leel_value_clear(&block_value);
        return LEEL_BLOCK_INVALID_ARGUMENT;
    }
    parser->position++;
    *out = block_value;
    return LEEL_BLOCK_OK;
}

static LeelEvalStatus lex_unit(LeelVm *vm, const void *source, size_t length, TokenList *tokens)
{
    LeelLexer lexer;

    leel_lexer_init(&lexer, source, length);
    for (;;) {
        LeelToken token = LEEL_TOKEN_INIT;
        LeelLexStatus status = leel_lexer_next(&lexer, &token);

        if (status == LEEL_LEX_EOF) {
            return LEEL_EVAL_OK;
        }
        if (status == LEEL_LEX_INCOMPLETE) {
            leel_vm_set_position(vm, lexer.line, lexer.column);
            leel_vm_set_context(vm, lexer.source + lexer.offset,
                                lexer.length - lexer.offset);
            leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                   "unterminated string at EOF");
            return LEEL_EVAL_INCOMPLETE;
        }
        if (status == LEEL_LEX_ERROR) {
            leel_vm_set_position(vm, lexer.error.line, lexer.error.column);
            leel_vm_set_diagnostic(vm,
                lexer.error.code == LEEL_LEX_ERROR_INTEGER_OVERFLOW ? LEEL_ERROR_INTEGER_OVERFLOW
                    : lexer.error.code == LEEL_LEX_ERROR_OUT_OF_MEMORY ? LEEL_ERROR_OUT_OF_MEMORY
                    : LEEL_ERROR_INVALID_ARGUMENT,
                lexer.error.message);
            return LEEL_EVAL_ERROR;
        }
        if (!append_token(tokens, &token)) {
            leel_token_clear(&token);
            leel_vm_set_diagnostic(vm, LEEL_ERROR_OUT_OF_MEMORY, "unable to store input tokens");
            return LEEL_EVAL_ERROR;
        }
    }
}

LeelEvalStatus leel_eval_unit(LeelVm *vm, const void *source, size_t length,
                              FILE *output, bool allow_exit)
{
    TokenList tokens = {0};
    LeelEvalStatus status;
    Parser parser;

    if (vm == NULL || (source == NULL && length != 0) || output == NULL) {
        if (vm != NULL) {
            leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT, "invalid evaluator input");
        }
        return LEEL_EVAL_ERROR;
    }
    leel_vm_set_diagnostic(vm, LEEL_ERROR_NONE, "");
    leel_vm_set_context(vm, NULL, 0);
    status = lex_unit(vm, source, length, &tokens);
    if (status != LEEL_EVAL_OK) {
        clear_tokens(&tokens);
        return status;
    }
    parser = (Parser){ tokens.tokens, tokens.count, 0, vm, output };
    status = validate_unit(&parser);
    if (status != LEEL_EVAL_OK) {
        clear_tokens(&tokens);
        return status;
    }
    parser.position = 0;
    while (parser.position < parser.count) {
        LeelToken *token = &parser.tokens[parser.position];
        const LeelPrimitive *primitive;
        LeelBlock *target;
        LeelBlockSlotRef slot;
        NameResolution resolution;

        leel_vm_set_position(vm, token->line, token->column);
        leel_vm_set_context(vm, token->source, token->length);
        if (token->type == LEEL_TOKEN_NAME && parser.position + 1 < parser.count
                && parser.tokens[parser.position + 1].type == LEEL_TOKEN_COLON) {
            if (!eval_declaration(&parser, &vm->root, NULL, 0, NULL)) {
                status = LEEL_EVAL_ERROR;
                break;
            }
            continue;
        }
        if (token->type == LEEL_TOKEN_LBRACE) {
            LeelValue block = LEEL_VALUE_INIT;
            if (build_block(&parser, &vm->root, NULL, 1, NULL, false, &block) != LEEL_BLOCK_OK) {
                status = LEEL_EVAL_ERROR;
                break;
            }
            if (!leel_vm_push(vm, &block)) {
                leel_value_clear(&block);
                status = LEEL_EVAL_ERROR;
                break;
            }
            leel_value_clear(&block);
            continue;
        }
        if (token->type == LEEL_TOKEN_INTEGER) {
            LeelValue value = leel_value_int(token->integer);
            if (!leel_vm_push(vm, &value)) {
                status = LEEL_EVAL_ERROR;
                break;
            }
            parser.position++;
            continue;
        }
        if (token->type == LEEL_TOKEN_STRING) {
            if (!leel_vm_push(vm, &token->string)) {
                status = LEEL_EVAL_ERROR;
                break;
            }
            parser.position++;
            continue;
        }
        if (token->type == LEEL_TOKEN_QUOTE) {
            LeelValue value = LEEL_VALUE_INIT;
            size_t end;
            if (!read_path_value(&parser, &vm->root, NULL, parser.position + 1,
                                 &end, true, &value)) {
                status = LEEL_EVAL_ERROR;
                break;
            }
            if (!leel_vm_push(vm, &value)) {
                leel_value_clear(&value);
                status = LEEL_EVAL_ERROR;
                break;
            }
            leel_value_clear(&value);
            parser.position = end;
            continue;
        }
        if (token->type == LEEL_TOKEN_ARROW) {
            ResolvedPath path;
            LeelValue value = LEEL_VALUE_INIT;
            size_t end;
            LeelBlockStatus block_status;
            if (!resolve_path(&parser, &vm->root, NULL, parser.position + 1, &end, &path)) {
                status = LEEL_EVAL_ERROR;
                break;
            }
            if (!leel_vm_peek(vm, 0, &value)) {
                status = LEEL_EVAL_ERROR;
                break;
            }
            block_status = leel_block_write(path.owner, path.slot, &value);
            leel_value_clear(&value);
            if (block_status != LEEL_BLOCK_OK) {
                fail_block_status(&parser, token, block_status);
                status = LEEL_EVAL_ERROR;
                break;
            }
            if (!leel_vm_drop(vm)) {
                status = LEEL_EVAL_ERROR;
                break;
            }
            parser.position = end;
            continue;
        }
        if (token_is_name(token, "exit")) {
            if (allow_exit) {
                status = LEEL_EVAL_EXIT;
            } else {
                leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                       "exit is only available in the REPL");
                status = LEEL_EVAL_ERROR;
            }
            break;
        }
        if (token->type == LEEL_TOKEN_NAME) {
            if (parser.position + 1 < parser.count
                    && (parser.tokens[parser.position + 1].type == LEEL_TOKEN_DOT
                        || parser.tokens[parser.position + 1].type == LEEL_TOKEN_LBRACKET)) {
                LeelValue value = LEEL_VALUE_INIT;
                size_t end;
                if (!read_path_value(&parser, &vm->root, NULL, parser.position,
                                     &end, false, &value)) {
                    status = LEEL_EVAL_ERROR;
                    break;
                }
                if (!leel_vm_push(vm, &value)) {
                    leel_value_clear(&value);
                    status = LEEL_EVAL_ERROR;
                    break;
                }
                leel_value_clear(&value);
                parser.position = end;
                continue;
            }
            if (token_is_name(token, "execute")) {
                if (!leel_execute_stack_block(vm, output)) {
                    status = LEEL_EVAL_ERROR;
                    break;
                }
                parser.position++;
                continue;
            }
            LeelValue value = LEEL_VALUE_INIT;
            resolution = resolve_name(&vm->root, token, NULL, &target, &slot);
            if (resolution == NAME_FOUND) {
                LeelBlockStatus block_status = leel_block_read(target, slot, &value);
                if (block_status != LEEL_BLOCK_OK) {
                    fail_block_status(&parser, token, block_status);
                    status = LEEL_EVAL_ERROR;
                    break;
                }
                if (value.type == LEEL_VALUE_BLOCK && value.as.block->has_contract) {
                    if (!leel_execute_block(vm, value.as.block, output)) {
                        leel_value_clear(&value);
                        status = LEEL_EVAL_ERROR;
                        break;
                    }
                    leel_value_clear(&value);
                    parser.position++;
                    continue;
                }
                if (!leel_vm_push(vm, &value)) {
                    leel_value_clear(&value);
                    status = LEEL_EVAL_ERROR;
                    break;
                }
                leel_value_clear(&value);
                parser.position++;
                continue;
            }
        }
        primitive = primitive_token(token);
        if (primitive == NULL) {
            parser_error(&parser, token, LEEL_ERROR_UNKNOWN_PRIMITIVE, "unknown name");
            status = LEEL_EVAL_ERROR;
            break;
        }
        if (!leel_primitive_execute(vm, primitive->name, output)) {
            status = LEEL_EVAL_ERROR;
            break;
        }
        parser.position++;
    }
    clear_tokens(&tokens);
    return parser.position == parser.count ? LEEL_EVAL_OK : status;
}

static bool append_input(InputBuffer *buffer, unsigned char byte)
{
    void *grown;
    size_t capacity;

    if (buffer->length == SIZE_MAX
            || !leel_storage_reserve(buffer->bytes, buffer->capacity, buffer->length + 1,
                                     sizeof(*buffer->bytes), &grown, &capacity)) {
        return false;
    }
    buffer->bytes = (unsigned char *)grown;
    buffer->capacity = capacity;
    buffer->bytes[buffer->length++] = byte;
    return true;
}

static void print_diagnostic(FILE *errors, const LeelDiagnostic *diagnostic)
{
    const char *category;

    switch (diagnostic->category) {
    case LEEL_ERROR_INVALID_ARGUMENT: category = "syntax error"; break;
    case LEEL_ERROR_OUT_OF_MEMORY: category = "out of memory"; break;
    case LEEL_ERROR_STACK_UNDERFLOW: category = "stack underflow"; break;
    case LEEL_ERROR_UNKNOWN_PRIMITIVE: category = "unknown primitive"; break;
    case LEEL_ERROR_TYPE: category = "type error"; break;
    case LEEL_ERROR_INTEGER_OVERFLOW: category = "integer overflow"; break;
    case LEEL_ERROR_DIVIDE_BY_ZERO: category = "division by zero"; break;
    case LEEL_ERROR_IO: category = "I/O error"; break;
    default: category = "error"; break;
    }
    if (diagnostic->has_position) {
        (void)fprintf(errors, "error: %s at %lu:%lu", category,
                      (unsigned long)diagnostic->line, (unsigned long)diagnostic->column);
        if (diagnostic->context[0] != '\0') {
            (void)fprintf(errors, " near [%s]", diagnostic->context);
        }
        (void)fprintf(errors, ": %s\n", diagnostic->message);
    } else {
        (void)fprintf(errors, "error: %s: %s\n", category, diagnostic->message);
    }
}

int leel_run_stream(LeelVm *vm, FILE *input, FILE *output, FILE *errors,
                    LeelStreamMode mode, bool interactive)
{
    InputBuffer buffer = {0};
    size_t unit_start_line = 1;
    size_t next_line = 1;
    bool failed = false;

    if (vm == NULL || input == NULL || output == NULL || errors == NULL
            || (mode != LEEL_STREAM_REPL && mode != LEEL_STREAM_FILE)) {
        return 1;
    }
    interactive = interactive && mode == LEEL_STREAM_REPL;
    if (interactive) {
        (void)fprintf(output, "LEEL %s\n", LEEL_VERSION);
    }
    for (;;) {
        int byte;
        bool got_line = false;
        size_t line_breaks = 0;

        if (interactive) {
            (void)fputs(buffer.length == 0 ? "> " : "... ", output);
            if (fflush(output) != 0) {
                (void)leel_vm_set_diagnostic(vm, LEEL_ERROR_IO, "prompt output error");
                print_diagnostic(errors, leel_vm_diagnostic(vm));
                free(buffer.bytes);
                return 1;
            }
        }
        while ((byte = fgetc(input)) != EOF) {
            got_line = true;
            if (!append_input(&buffer, (unsigned char)byte)) {
                (void)leel_vm_set_diagnostic(vm, LEEL_ERROR_OUT_OF_MEMORY, "unable to buffer input");
                print_diagnostic(errors, leel_vm_diagnostic(vm));
                free(buffer.bytes);
                return 1;
            }
            if (byte == '\n') {
                line_breaks++;
                break;
            }
        }
        if (ferror(input)) {
            (void)leel_vm_set_diagnostic(vm, LEEL_ERROR_IO, "input error");
            print_diagnostic(errors, leel_vm_diagnostic(vm));
            free(buffer.bytes);
            return 1;
        }
        if (!got_line && feof(input)) {
            if (buffer.length != 0) {
                LeelDiagnostic diagnostic = *leel_vm_diagnostic(vm);
                if (diagnostic.category == LEEL_ERROR_NONE) {
                    (void)leel_vm_set_position(vm, next_line, 1);
                    (void)leel_vm_set_context(vm, NULL, 0);
                    (void)leel_vm_set_diagnostic(vm, LEEL_ERROR_INVALID_ARGUMENT,
                                                 "incomplete input at EOF");
                    diagnostic = *leel_vm_diagnostic(vm);
                } else {
                    diagnostic.line += unit_start_line - 1;
                }
                print_diagnostic(errors, &diagnostic);
                failed = true;
            }
            break;
        }
        next_line += line_breaks;
        if (buffer.length != 0) {
            LeelEvalStatus status = leel_eval_unit(vm, buffer.bytes, buffer.length,
                                                   output, mode == LEEL_STREAM_REPL);
            if (status == LEEL_EVAL_INCOMPLETE) {
                continue;
            }
            if (status == LEEL_EVAL_ERROR) {
                LeelDiagnostic diagnostic = *leel_vm_diagnostic(vm);
                diagnostic.line += unit_start_line - 1;
                print_diagnostic(errors, &diagnostic);
                failed = true;
                if (mode == LEEL_STREAM_FILE) {
                    free(buffer.bytes);
                    return 1;
                }
            } else if (status == LEEL_EVAL_EXIT) {
                free(buffer.bytes);
                return !interactive && failed ? 1 : 0;
            } else if (interactive) {
                (void)fputs("ok\n", output);
            }
            buffer.length = 0;
            unit_start_line = next_line;
        }
        if (!got_line && feof(input)) {
            break;
        }
    }
    free(buffer.bytes);
    return failed && (mode == LEEL_STREAM_FILE || !interactive) ? 1 : 0;
}
