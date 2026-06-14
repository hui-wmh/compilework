#ifndef PARSER_H
#define PARSER_H

#include "ast.h"
#include "lexer.h"

typedef enum {
    PARSE_ERROR_NONE = 0,
    PARSE_ERROR_UNEXPECTED_TOKEN,
    PARSE_ERROR_EXPECTED_TOKEN,
    PARSE_ERROR_UNBALANCED_BRACES,
    PARSE_ERROR_UNEXPECTED_EOF,
    PARSE_ERROR_NESTING_TOO_DEEP
} ParseErrorType;

typedef struct ParseErrorInfo {
    int line;
    int column;
    ParseErrorType type;
    const char* message;
    struct ParseErrorInfo* next;
} ParseErrorInfo;

typedef struct {
    Lexer* lexer;
    Token current_token;
    int errors_count;
    int max_depth;
    int current_depth;
    ParseErrorInfo* errors;
} Parser;

Parser* parser_create(Lexer* lexer);
void parser_destroy(Parser* parser);
ASTNode* parser_parse(Parser* parser);
ParseErrorInfo* parser_get_errors(Parser* parser);
const char* parse_error_type_to_string(ParseErrorType type);

#endif