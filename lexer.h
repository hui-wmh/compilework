#ifndef LEXER_H
#define LEXER_H

#include "token.h"

// 错误信息结构体
typedef struct LexerError {
    int line;
    int column;
    ErrorCode code;
    const char* message;
    struct LexerError* next;
} LexerError;

typedef struct {
    FILE* input_file;
    int current_line;
    int current_column;
    LexerError* errors;  // 错误列表
} Lexer;

Lexer* lexer_create(const char* filename);
void lexer_destroy(Lexer* lexer);
Token get_next_token(Lexer* lexer);
Token peek_token(Lexer* lexer);

// 获取错误列表
LexerError* lexer_get_errors(Lexer* lexer);

#endif