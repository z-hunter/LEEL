#include "lexer.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void check(bool condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        exit(EXIT_FAILURE);
    }
}

static LeelToken next_token(LeelLexer *lexer, LeelTokenType expected)
{
    LeelToken token = LEEL_TOKEN_INIT;
    LeelLexStatus status = leel_lexer_next(lexer, &token);

    if (status != LEEL_LEX_TOKEN || token.type != expected) {
        fprintf(stderr, "expected token kind %d, got status %d kind %d at %zu:%zu\n",
                (int)expected, (int)status, (int)token.type, token.line, token.column);
        exit(EXIT_FAILURE);
    }
    return token;
}

static void expect_end(LeelLexer *lexer)
{
    LeelToken token = LEEL_TOKEN_INIT;
    check(leel_lexer_next(lexer, &token) == LEEL_LEX_EOF, "read end of input");
}

static void test_punctuation_and_source_spans(void)
{
    static const char source[] = "foo-bar:->--.s.path[]{}();+-*/'";
    static const LeelTokenType expected[] = {
        LEEL_TOKEN_NAME, LEEL_TOKEN_COLON, LEEL_TOKEN_ARROW,
        LEEL_TOKEN_CONTRACT_SEPARATOR, LEEL_TOKEN_DOT_S, LEEL_TOKEN_DOT,
        LEEL_TOKEN_NAME, LEEL_TOKEN_LBRACKET, LEEL_TOKEN_RBRACKET,
        LEEL_TOKEN_LBRACE, LEEL_TOKEN_RBRACE, LEEL_TOKEN_LPAREN,
        LEEL_TOKEN_RPAREN, LEEL_TOKEN_SEMICOLON, LEEL_TOKEN_PLUS,
        LEEL_TOKEN_MINUS, LEEL_TOKEN_STAR, LEEL_TOKEN_SLASH, LEEL_TOKEN_QUOTE
    };
    LeelLexer lexer;
    size_t index;
    LeelToken token = LEEL_TOKEN_INIT;

    leel_lexer_init(&lexer, source, sizeof(source) - 1);
    for (index = 0; index < sizeof(expected) / sizeof(expected[0]); index++) {
        token = next_token(&lexer, expected[index]);
        if (index == 0) {
            check(token.line == 1 && token.column == 1, "name start position");
            check(token.length == 7 && memcmp(token.source, "foo-bar", 7) == 0,
                  "name span borrows exact source bytes");
        }
        leel_token_clear(&token);
    }
    expect_end(&lexer);
}

static void test_integer_boundaries_and_adjacency(void)
{
    static const char source[] = "-9223372036854775808 9223372036854775807 -0 1 - 2";
    LeelLexer lexer;
    LeelToken token = LEEL_TOKEN_INIT;

    leel_lexer_init(&lexer, source, sizeof(source) - 1);
    token = next_token(&lexer, LEEL_TOKEN_INTEGER);
    check(token.integer == INT64_MIN && token.length == 20, "minimum int64 literal");
    leel_token_clear(&token);
    token = next_token(&lexer, LEEL_TOKEN_INTEGER);
    check(token.integer == INT64_MAX, "maximum int64 literal");
    leel_token_clear(&token);
    token = next_token(&lexer, LEEL_TOKEN_INTEGER);
    check(token.integer == 0, "negative zero");
    leel_token_clear(&token);
    token = next_token(&lexer, LEEL_TOKEN_INTEGER);
    check(token.integer == 1, "left integer around operator");
    leel_token_clear(&token);
    token = next_token(&lexer, LEEL_TOKEN_MINUS);
    leel_token_clear(&token);
    token = next_token(&lexer, LEEL_TOKEN_INTEGER);
    check(token.integer == 2, "right integer around spaced minus");
    leel_token_clear(&token);
    expect_end(&lexer);

    leel_lexer_init(&lexer, "9223372036854775808", 19);
    check(leel_lexer_next(&lexer, &token) == LEEL_LEX_ERROR, "positive overflow is lexical error");
    check(lexer.error.code == LEEL_LEX_ERROR_INTEGER_OVERFLOW
              && lexer.error.line == 1 && lexer.error.column == 1,
          "overflow diagnostic has token position");
    leel_token_clear(&token);
    leel_lexer_init(&lexer, "-9223372036854775809", 20);
    check(leel_lexer_next(&lexer, &token) == LEEL_LEX_ERROR, "negative overflow is lexical error");
    check(lexer.error.code == LEEL_LEX_ERROR_INTEGER_OVERFLOW, "negative overflow category");
    leel_lexer_init(&lexer, "12abc", 5);
    check(leel_lexer_next(&lexer, &token) == LEEL_LEX_ERROR, "numeric identifier adjacency errors");
    check(lexer.error.code == LEEL_LEX_ERROR_UNEXPECTED_BYTE, "numeric adjacency category");
}

static void test_string_escapes_comments_and_crlf(void)
{
    static const char source[] = "\"//" "\\\\" "\\\"" "\\n" "\\t" "\" // ignored\r\nname";
    static const unsigned char expected[] = { '/', '/', '\\', '"', '\n', '\t' };
    static const char lines[] = "// comment\r\n1/2// tail\r\nname";
    LeelLexer lexer;
    LeelToken token = LEEL_TOKEN_INIT;

    leel_lexer_init(&lexer, source, sizeof(source) - 1);
    token = next_token(&lexer, LEEL_TOKEN_STRING);
    check(token.line == 1 && token.column == 1, "string source position");
    if (token.string.type != LEEL_VALUE_STRING
            || leel_value_string_length(&token.string) != sizeof(expected)
            || memcmp(leel_value_string_bytes(&token.string), expected, sizeof(expected)) != 0) {
        size_t index;
        fprintf(stderr, "decoded length %zu, expected %zu: ",
                leel_value_string_length(&token.string), sizeof(expected));
        for (index = 0; index < leel_value_string_length(&token.string); index++) {
            fprintf(stderr, "%02x ", leel_value_string_bytes(&token.string)[index]);
        }
        fputc('\n', stderr);
        exit(EXIT_FAILURE);
    }
    check(token.length > leel_value_string_length(&token.string), "string span includes raw syntax");
    leel_token_clear(&token);
    token = next_token(&lexer, LEEL_TOKEN_NAME);
    check(token.line == 2 && token.column == 1, "CRLF counts as one line break");
    leel_token_clear(&token);
    expect_end(&lexer);

    leel_lexer_init(&lexer, lines, sizeof(lines) - 1);
    token = next_token(&lexer, LEEL_TOKEN_INTEGER);
    check(token.integer == 1 && token.line == 2 && token.column == 1, "comment and CRLF skipped");
    leel_token_clear(&token);
    token = next_token(&lexer, LEEL_TOKEN_SLASH);
    check(token.line == 2 && token.column == 2, "single slash remains division token");
    leel_token_clear(&token);
    token = next_token(&lexer, LEEL_TOKEN_INTEGER);
    check(token.integer == 2 && token.line == 2 && token.column == 3, "integer after division");
    leel_token_clear(&token);
    token = next_token(&lexer, LEEL_TOKEN_NAME);
    check(token.line == 3 && token.column == 1, "line after comment");
    leel_token_clear(&token);
    expect_end(&lexer);
}

static void test_long_strings(void)
{
    static const char source[] = "[[\n\r\na\\\"b]] [=[x]]y]=] [==[z]=]q]==] [[]] name";
    static const unsigned char first[] = { '\n', '\r', '\n', 'a', '\\', '"', 'b' };
    static const unsigned char second[] = { 'x', ']', ']', 'y' };
    static const unsigned char third[] = { 'z', ']', '=', ']', 'q' };
    LeelLexer lexer;
    LeelToken token = LEEL_TOKEN_INIT;

    leel_lexer_init(&lexer, source, sizeof(source) - 1);
    token = next_token(&lexer, LEEL_TOKEN_STRING);
    check(leel_value_string_length(&token.string) == sizeof(first)
              && memcmp(leel_value_string_bytes(&token.string), first, sizeof(first)) == 0,
          "level-zero long string preserves quotes, slashes, LF, and CRLF bytes");
    leel_token_clear(&token);
    token = next_token(&lexer, LEEL_TOKEN_STRING);
    check(leel_value_string_length(&token.string) == sizeof(second)
              && memcmp(leel_value_string_bytes(&token.string), second, sizeof(second)) == 0,
          "one-equals delimiter allows closing brackets in content");
    leel_token_clear(&token);
    token = next_token(&lexer, LEEL_TOKEN_STRING);
    check(leel_value_string_length(&token.string) == sizeof(third)
              && memcmp(leel_value_string_bytes(&token.string), third, sizeof(third)) == 0,
          "two-equals delimiter ignores shorter closing sequences");
    leel_token_clear(&token);
    token = next_token(&lexer, LEEL_TOKEN_STRING);
    check(leel_value_string_length(&token.string) == 0, "empty long string");
    leel_token_clear(&token);
    token = next_token(&lexer, LEEL_TOKEN_NAME);
    check(token.line == 3 && token.column == 38, "token position after multiline long string");
    leel_token_clear(&token);
    expect_end(&lexer);
}

static void test_incomplete_and_error_cases(void)
{
    static const char multiline[] = "\"a\r\nb\" name";
    static const unsigned char expected_multiline[] = { 'a', '\n', 'b' };
    LeelLexer lexer;
    LeelToken token = LEEL_TOKEN_INIT;

    leel_lexer_init(&lexer, "\"unfinished", 11);
    check(leel_lexer_next(&lexer, &token) == LEEL_LEX_INCOMPLETE, "unterminated string is incomplete");
    check(lexer.offset == 0 && lexer.error.code == LEEL_LEX_ERROR_NONE,
          "incomplete string keeps cursor at token start");
    leel_lexer_init(&lexer, "\"tail\\", 6);
    check(leel_lexer_next(&lexer, &token) == LEEL_LEX_INCOMPLETE, "trailing escape is incomplete");
    leel_lexer_init(&lexer, "[=[unfinished]]", 15);
    check(leel_lexer_next(&lexer, &token) == LEEL_LEX_INCOMPLETE,
          "long string requires its matching equals delimiter at EOF");
    check(lexer.offset == 0 && lexer.error.code == LEEL_LEX_ERROR_NONE,
          "incomplete long string keeps cursor at token start");
    leel_lexer_init(&lexer, "\"bad\\q\"", 7);
    check(leel_lexer_next(&lexer, &token) == LEEL_LEX_ERROR, "unknown escape is error");
    check(lexer.error.code == LEEL_LEX_ERROR_INVALID_ESCAPE
              && lexer.error.line == 1 && lexer.error.column == 5,
          "escape error position");
    leel_lexer_init(&lexer, multiline, sizeof(multiline) - 1);
    token = next_token(&lexer, LEEL_TOKEN_STRING);
    check(token.string.type == LEEL_VALUE_STRING
              && leel_value_string_length(&token.string) == sizeof(expected_multiline)
              && memcmp(leel_value_string_bytes(&token.string), expected_multiline,
                        sizeof(expected_multiline)) == 0,
          "raw CRLF in string becomes one newline byte");
    leel_token_clear(&token);
    token = next_token(&lexer, LEEL_TOKEN_NAME);
    check(token.line == 2 && token.column == 4, "multiline string updates source position");
    leel_token_clear(&token);
    leel_lexer_init(&lexer, "{", 1);
    token = next_token(&lexer, LEEL_TOKEN_LBRACE);
    leel_token_clear(&token);
    expect_end(&lexer);
    leel_lexer_init(&lexer, "%", 1);
    check(leel_lexer_next(&lexer, &token) == LEEL_LEX_ERROR, "unexpected byte is error");
    check(lexer.error.code == LEEL_LEX_ERROR_UNEXPECTED_BYTE, "unexpected byte category");
}

int main(void)
{
    test_punctuation_and_source_spans();
    test_integer_boundaries_and_adjacency();
    test_string_escapes_comments_and_crlf();
    test_long_strings();
    test_incomplete_and_error_cases();
    puts("Lexer tests passed");
    return EXIT_SUCCESS;
}
