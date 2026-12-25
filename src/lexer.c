#include "lexer.h"

#include <stdlib.h>
#include <string.h>

static bool is_digit(unsigned char byte)
{
    return byte >= (unsigned char)'0' && byte <= (unsigned char)'9';
}

static bool is_name_start(unsigned char byte)
{
    return (byte >= (unsigned char)'a' && byte <= (unsigned char)'z')
        || (byte >= (unsigned char)'A' && byte <= (unsigned char)'Z')
        || byte == (unsigned char)'_';
}

static bool is_name_continue(unsigned char byte)
{
    return is_name_start(byte) || is_digit(byte) || byte == (unsigned char)'-';
}

static bool at_end(const LeelLexer *lexer)
{
    return lexer->offset >= lexer->length;
}

static unsigned char current(const LeelLexer *lexer)
{
    return lexer->source[lexer->offset];
}

static unsigned char following(const LeelLexer *lexer)
{
    return lexer->offset + 1 < lexer->length ? lexer->source[lexer->offset + 1] : 0;
}

static void advance(LeelLexer *lexer)
{
    unsigned char byte = current(lexer);

    lexer->offset++;
    if (byte == (unsigned char)'\r') {
        if (!at_end(lexer) && current(lexer) == (unsigned char)'\n') {
            lexer->offset++;
        }
        lexer->line++;
        lexer->column = 1;
    } else if (byte == (unsigned char)'\n') {
        lexer->line++;
        lexer->column = 1;
    } else {
        lexer->column++;
    }
}

static LeelLexStatus lex_error(LeelLexer *lexer, LeelLexErrorCode code,
                              const char *message, size_t line, size_t column)
{
    lexer->error = (LeelLexError){ code, message, line, column };
    return LEEL_LEX_ERROR;
}

static void skip_layout(LeelLexer *lexer)
{
    for (;;) {
        while (!at_end(lexer)) {
            unsigned char byte = current(lexer);
            if (byte == (unsigned char)' ' || byte == (unsigned char)'\t'
                    || byte == (unsigned char)'\r' || byte == (unsigned char)'\n'
                    || byte == (unsigned char)'\v' || byte == (unsigned char)'\f') {
                advance(lexer);
            } else {
                break;
            }
        }
        if (!at_end(lexer) && current(lexer) == (unsigned char)'/'
                && following(lexer) == (unsigned char)'/') {
            while (!at_end(lexer) && current(lexer) != (unsigned char)'\r'
                    && current(lexer) != (unsigned char)'\n') {
                advance(lexer);
            }
        } else {
            return;
        }
    }
}

static LeelLexStatus token(LeelLexer *lexer, LeelToken *out, LeelTokenType type,
                           size_t start, size_t line, size_t column)
{
    out->type = type;
    out->line = line;
    out->column = column;
    out->source = lexer->source + start;
    out->length = lexer->offset - start;
    return LEEL_LEX_TOKEN;
}

static LeelLexStatus lex_integer(LeelLexer *lexer, LeelToken *out,
                                 size_t start, size_t line, size_t column, bool negative)
{
    uint64_t magnitude = 0;
    uint64_t limit = (uint64_t)INT64_MAX + (negative ? UINT64_C(1) : UINT64_C(0));
    bool has_digit = false;

    if (negative) {
        advance(lexer);
    }
    while (!at_end(lexer) && is_digit(current(lexer))) {
        uint64_t digit = (uint64_t)(current(lexer) - (unsigned char)'0');
        has_digit = true;
        if (magnitude > (limit - digit) / UINT64_C(10)) {
            return lex_error(lexer, LEEL_LEX_ERROR_INTEGER_OVERFLOW,
                             "integer literal out of int64 range", line, column);
        }
        magnitude = magnitude * UINT64_C(10) + digit;
        advance(lexer);
    }
    if (!has_digit) {
        return lex_error(lexer, LEEL_LEX_ERROR_UNEXPECTED_BYTE, "expected digit", line, column);
    }
    if (!at_end(lexer) && is_name_start(current(lexer))) {
        return lex_error(lexer, LEEL_LEX_ERROR_UNEXPECTED_BYTE,
                         "identifier cannot immediately follow integer", lexer->line, lexer->column);
    }
    out->integer = negative && magnitude == (uint64_t)INT64_MAX + UINT64_C(1)
        ? INT64_MIN : negative ? -(int64_t)magnitude : (int64_t)magnitude;
    return token(lexer, out, LEEL_TOKEN_INTEGER, start, line, column);
}

static bool decode_escape(unsigned char escape, unsigned char *decoded)
{
    switch (escape) {
    case (unsigned char)'\\': *decoded = (unsigned char)'\\'; return true;
    case (unsigned char)'"': *decoded = (unsigned char)'"'; return true;
    case (unsigned char)'n': *decoded = (unsigned char)'\n'; return true;
    case (unsigned char)'t': *decoded = (unsigned char)'\t'; return true;
    default: return false;
    }
}

static LeelLexStatus lex_string(LeelLexer *lexer, LeelToken *out,
                                size_t start, size_t line, size_t column)
{
    LeelLexer scan = *lexer;
    size_t length = 0;
    size_t end;
    size_t index;
    bool closed = false;
    unsigned char *decoded;

    advance(&scan);
    while (!at_end(&scan)) {
        unsigned char byte = current(&scan);
        if (byte == (unsigned char)'"') {
            advance(&scan);
            closed = true;
            break;
        }
        if (byte == (unsigned char)'\\') {
            size_t escape_line = scan.line;
            size_t escape_column = scan.column;
            unsigned char ignored;
            advance(&scan);
            if (at_end(&scan)) {
                return LEEL_LEX_INCOMPLETE;
            }
            byte = current(&scan);
            if (!decode_escape(byte, &ignored)) {
                return lex_error(lexer, LEEL_LEX_ERROR_INVALID_ESCAPE,
                                 "invalid string escape", escape_line, escape_column);
            }
            length++;
            advance(&scan);
        } else {
            length++;
            advance(&scan);
        }
    }
    if (!closed) {
        return LEEL_LEX_INCOMPLETE;
    }

    decoded = (unsigned char *)malloc(length == 0 ? 1 : length);
    if (decoded == NULL) {
        return lex_error(lexer, LEEL_LEX_ERROR_OUT_OF_MEMORY,
                         "unable to allocate string value", line, column);
    }
    end = scan.offset - 1;
    index = start + 1;
    length = 0;
    while (index < end) {
        unsigned char byte = lexer->source[index++];
        if (byte == (unsigned char)'\\') {
            if (!decode_escape(lexer->source[index++], &decoded[length])) {
                free(decoded);
                return lex_error(lexer, LEEL_LEX_ERROR_INVALID_ESCAPE,
                                 "invalid string escape", line, column);
            }
            length++;
        } else if (byte == (unsigned char)'\r') {
            decoded[length++] = (unsigned char)'\n';
            if (index < end && lexer->source[index] == (unsigned char)'\n') {
                index++;
            }
        } else if (byte == (unsigned char)'\n') {
            decoded[length++] = (unsigned char)'\n';
        } else {
            decoded[length++] = byte;
        }
    }
    if (!leel_value_string(decoded, length, &out->string)) {
        free(decoded);
        return lex_error(lexer, LEEL_LEX_ERROR_OUT_OF_MEMORY,
                         "unable to allocate string value", line, column);
    }
    free(decoded);
    *lexer = scan;
    return token(lexer, out, LEEL_TOKEN_STRING, start, line, column);
}

static bool is_long_string_close(const LeelLexer *lexer, size_t equals)
{
    size_t index = lexer->offset;
    size_t count = 0;

    if (at_end(lexer) || current(lexer) != (unsigned char)']') {
        return false;
    }
    index++;
    while (count < equals && index < lexer->length
            && lexer->source[index] == (unsigned char)'=') {
        index++;
        count++;
    }
    return count == equals && index < lexer->length
        && lexer->source[index] == (unsigned char)']';
}

static LeelLexStatus lex_long_string(LeelLexer *lexer, LeelToken *out,
                                     size_t start, size_t line, size_t column,
                                     size_t equals)
{
    LeelLexer scan = *lexer;
    size_t content_start;
    size_t content_length;
    size_t index;

    advance(&scan); /* [ */
    while (!at_end(&scan) && current(&scan) == (unsigned char)'=') {
        advance(&scan);
    }
    advance(&scan); /* [ */
    content_start = scan.offset;
    while (!at_end(&scan) && !is_long_string_close(&scan, equals)) {
        advance(&scan);
    }
    if (at_end(&scan)) {
        return LEEL_LEX_INCOMPLETE;
    }
    content_length = scan.offset - content_start;
    advance(&scan); /* ] */
    for (index = 0; index < equals + 1; index++) {
        advance(&scan);
    }
    if (!leel_value_string(lexer->source + content_start, content_length, &out->string)) {
        return lex_error(lexer, LEEL_LEX_ERROR_OUT_OF_MEMORY,
                         "unable to allocate string value", line, column);
    }
    *lexer = scan;
    return token(lexer, out, LEEL_TOKEN_STRING, start, line, column);
}

void leel_lexer_init(LeelLexer *lexer, const void *source, size_t length)
{
    if (lexer == NULL) {
        return;
    }
    lexer->source = (const unsigned char *)source;
    lexer->length = length;
    lexer->offset = 0;
    lexer->line = 1;
    lexer->column = 1;
    lexer->error = (LeelLexError){ LEEL_LEX_ERROR_NONE, "", 0, 0 };
}

void leel_token_clear(LeelToken *token)
{
    if (token == NULL) {
        return;
    }
    leel_value_clear(&token->string);
    *token = (LeelToken)LEEL_TOKEN_INIT;
}

LeelLexStatus leel_lexer_next(LeelLexer *lexer, LeelToken *out)
{
    size_t line;
    size_t column;
    size_t start;
    size_t equals;
    size_t probe;
    unsigned char byte;
    LeelTokenType type;

    if (lexer == NULL || out == NULL || out->type != LEEL_TOKEN_NONE
            || out->string.type != LEEL_VALUE_NONE
            || (lexer->source == NULL && lexer->length != 0)) {
        if (lexer != NULL) {
            return lex_error(lexer, LEEL_LEX_ERROR_INVALID_ARGUMENT,
                             "invalid lexer or token output", lexer->line, lexer->column);
        }
        return LEEL_LEX_ERROR;
    }
    lexer->error = (LeelLexError){ LEEL_LEX_ERROR_NONE, "", 0, 0 };
    skip_layout(lexer);
    if (at_end(lexer)) {
        return LEEL_LEX_EOF;
    }
    line = lexer->line;
    column = lexer->column;
    start = lexer->offset;
    byte = current(lexer);

    if (is_name_start(byte)) {
        do {
            advance(lexer);
        } while (!at_end(lexer) && is_name_continue(current(lexer)));
        return token(lexer, out, LEEL_TOKEN_NAME, start, line, column);
    }
    if (is_digit(byte)) {
        return lex_integer(lexer, out, start, line, column, false);
    }
    if (byte == (unsigned char)'-') {
        if (following(lexer) == (unsigned char)'>') {
            advance(lexer);
            advance(lexer);
            return token(lexer, out, LEEL_TOKEN_ARROW, start, line, column);
        }
        if (following(lexer) == (unsigned char)'-') {
            advance(lexer);
            advance(lexer);
            return token(lexer, out, LEEL_TOKEN_CONTRACT_SEPARATOR, start, line, column);
        }
        /* A contiguous minus and digit is a signed literal; binary minus is standalone. */
        if (is_digit(following(lexer))) {
            return lex_integer(lexer, out, start, line, column, true);
        }
        advance(lexer);
        return token(lexer, out, LEEL_TOKEN_MINUS, start, line, column);
    }
    if (byte == (unsigned char)'"') {
        return lex_string(lexer, out, start, line, column);
    }
    if (byte == (unsigned char)'[') {
        probe = start + 1;
        equals = 0;
        while (probe < lexer->length && lexer->source[probe] == (unsigned char)'=') {
            probe++;
            equals++;
        }
        if (probe < lexer->length && lexer->source[probe] == (unsigned char)'[') {
            return lex_long_string(lexer, out, start, line, column, equals);
        }
    }
    if (byte == (unsigned char)'.') {
        if (following(lexer) == (unsigned char)'s'
                && (lexer->length - lexer->offset == 2
                    || !is_name_continue(lexer->source[lexer->offset + 2]))) {
            advance(lexer);
            advance(lexer);
            return token(lexer, out, LEEL_TOKEN_DOT_S, start, line, column);
        }
        advance(lexer);
        return token(lexer, out, LEEL_TOKEN_DOT, start, line, column);
    }

    switch (byte) {
    case (unsigned char)':': type = LEEL_TOKEN_COLON; break;
    case (unsigned char)';': type = LEEL_TOKEN_SEMICOLON; break;
    case (unsigned char)'{': type = LEEL_TOKEN_LBRACE; break;
    case (unsigned char)'}': type = LEEL_TOKEN_RBRACE; break;
    case (unsigned char)'(': type = LEEL_TOKEN_LPAREN; break;
    case (unsigned char)')': type = LEEL_TOKEN_RPAREN; break;
    case (unsigned char)'[': type = LEEL_TOKEN_LBRACKET; break;
    case (unsigned char)']': type = LEEL_TOKEN_RBRACKET; break;
    case (unsigned char)'+': type = LEEL_TOKEN_PLUS; break;
    case (unsigned char)'*': type = LEEL_TOKEN_STAR; break;
    case (unsigned char)'/':
        type = LEEL_TOKEN_SLASH;
        break;
    case (unsigned char)'\'': type = LEEL_TOKEN_QUOTE; break;
    default:
        return lex_error(lexer, LEEL_LEX_ERROR_UNEXPECTED_BYTE,
                         "unexpected byte in source", line, column);
    }
    advance(lexer);
    return token(lexer, out, type, start, line, column);
}
