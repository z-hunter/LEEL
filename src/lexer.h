#ifndef LEEL_LEXER_H
#define LEEL_LEXER_H

#include "value.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    LEEL_TOKEN_NONE = 0,
    LEEL_TOKEN_NAME,
    LEEL_TOKEN_INTEGER,
    LEEL_TOKEN_STRING,
    LEEL_TOKEN_COLON,
    LEEL_TOKEN_SEMICOLON,
    LEEL_TOKEN_LBRACE,
    LEEL_TOKEN_RBRACE,
    LEEL_TOKEN_LPAREN,
    LEEL_TOKEN_RPAREN,
    LEEL_TOKEN_LBRACKET,
    LEEL_TOKEN_RBRACKET,
    /* Dot and quote stay standalone; the parser composes paths and references. */
    LEEL_TOKEN_DOT,
    LEEL_TOKEN_DOT_S,
    LEEL_TOKEN_CONTRACT_SEPARATOR,
    LEEL_TOKEN_PLUS,
    LEEL_TOKEN_MINUS,
    LEEL_TOKEN_STAR,
    LEEL_TOKEN_SLASH,
    LEEL_TOKEN_ARROW,
    LEEL_TOKEN_QUOTE
} LeelTokenType;

typedef struct {
    LeelTokenType type;
    size_t line;
    size_t column;
    const unsigned char *source;
    size_t length;
    int64_t integer;
    LeelValue string;
} LeelToken;

#define LEEL_TOKEN_INIT { LEEL_TOKEN_NONE, 0, 0, NULL, 0, 0, LEEL_VALUE_INIT }

typedef enum {
    LEEL_LEX_TOKEN,
    LEEL_LEX_EOF,
    LEEL_LEX_INCOMPLETE,
    LEEL_LEX_ERROR
} LeelLexStatus;

typedef enum {
    LEEL_LEX_ERROR_NONE = 0,
    LEEL_LEX_ERROR_INVALID_ARGUMENT,
    LEEL_LEX_ERROR_UNEXPECTED_BYTE,
    LEEL_LEX_ERROR_INVALID_ESCAPE,
    LEEL_LEX_ERROR_INTEGER_OVERFLOW,
    LEEL_LEX_ERROR_OUT_OF_MEMORY
} LeelLexErrorCode;

typedef struct {
    LeelLexErrorCode code;
    const char *message;
    size_t line;
    size_t column;
} LeelLexError;

typedef struct {
    const unsigned char *source;
    size_t length;
    size_t offset;
    size_t line;
    size_t column;
    LeelLexError error;
} LeelLexer;

/* Source spans borrow the input bytes; string Values own decoded bytes until token_clear. */
void leel_lexer_init(LeelLexer *lexer, const void *source, size_t length);
LeelLexStatus leel_lexer_next(LeelLexer *lexer, LeelToken *token);
void leel_token_clear(LeelToken *token);

#endif
