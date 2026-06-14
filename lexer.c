#include "lexer.h"
#include "common.h"

// 错误报告函数声明
void error_report(ErrorCode code, const char* file, int line, int column, const char* message);
const char* get_error_message(ErrorCode code);

static const char* keywords[] = {
    "int", "float", "void", "char", "if", "else", "while", "return", "break", "continue", "for", "do",
    "switch", "case", "default", "struct", "union", "typedef", "static", "extern", "const",
    "read", "write"
};

static const TokenType keyword_types[] = {
    TOKEN_KEYWORD_INT, TOKEN_KEYWORD_FLOAT, TOKEN_KEYWORD_VOID, TOKEN_KEYWORD_CHAR,
    TOKEN_KEYWORD_IF, TOKEN_KEYWORD_ELSE, TOKEN_KEYWORD_WHILE,
    TOKEN_KEYWORD_RETURN, TOKEN_KEYWORD_BREAK, TOKEN_KEYWORD_CONTINUE,
    TOKEN_KEYWORD_FOR, TOKEN_KEYWORD_DO,
    TOKEN_KEYWORD_SWITCH, TOKEN_KEYWORD_CASE, TOKEN_KEYWORD_DEFAULT,
    TOKEN_KEYWORD_STRUCT, TOKEN_KEYWORD_UNION, TOKEN_KEYWORD_TYPEDEF,
    TOKEN_KEYWORD_STATIC, TOKEN_KEYWORD_EXTERN, TOKEN_KEYWORD_CONST,
    TOKEN_KEYWORD_READ, TOKEN_KEYWORD_WRITE
};

#define KEYWORD_COUNT (sizeof(keywords) / sizeof(keywords[0]))

static int lexer_read_char(Lexer* lexer) {
    return fgetc(lexer->input_file);
}

static void lexer_unread_char(Lexer* lexer, int c) {
    ungetc(c, lexer->input_file);
}

static TokenType check_keyword(const char* identifier) {
    for (size_t i = 0; i < KEYWORD_COUNT; i++) {
        if (strcmp(identifier, keywords[i]) == 0) {
            return keyword_types[i];
        }
    }
    return TOKEN_IDENTIFIER;
}

Lexer* lexer_create(const char* filename) {
    Lexer* lexer = (Lexer*)malloc(sizeof(Lexer));
    if (!lexer) {
        fprintf(stderr, "Fatal error: Memory allocation failed\n");
        exit(EXIT_FAILURE);
    }
    lexer->input_file = fopen(filename, "r");
    if (!lexer->input_file) {
        fprintf(stderr, "Error: Cannot open file '%s'\n", filename);
        free(lexer);
        return NULL;
    }
    lexer->current_line = 1;
    lexer->current_column = 1;
    lexer->errors = NULL;
    return lexer;
}

void lexer_destroy(Lexer* lexer) {
    if (lexer) {
        if (lexer->input_file) {
            fclose(lexer->input_file);
        }
        // 释放错误列表
        LexerError* error = lexer->errors;
        while (error != NULL) {
            LexerError* next = error->next;
            if (error->message) {
                free((void*)error->message);
            }
            free(error);
            error = next;
        }
        free(lexer);
    }
}

LexerError* lexer_get_errors(Lexer* lexer) {
    return lexer ? lexer->errors : NULL;
}

// 添加错误到列表
static void lexer_add_error(Lexer* lexer, int line, int column, ErrorCode code, const char* message) {
    LexerError* error = (LexerError*)malloc(sizeof(LexerError));
    if (error) {
        error->line = line;
        error->column = column;
        error->code = code;
        error->message = strdup(message);
        error->next = lexer->errors;
        lexer->errors = error;
    }
}

Token get_next_token(Lexer* lexer) {
    Token token;
    token.type = TOKEN_ERROR;
    token.value.str_value = NULL;
    token.line = lexer->current_line;
    token.column = lexer->current_column;
    
    int c = lexer_read_char(lexer);
    
    while (c == ' ' || c == '\t' || c == '\r') {
        lexer->current_column++;
        c = lexer_read_char(lexer);
    }
    
    token.line = lexer->current_line;
    token.column = lexer->current_column;
    
    if (c == EOF) {
        token.type = TOKEN_EOF;
        return token;
    }
    
    if (c == '\n') {
        lexer->current_line++;
        lexer->current_column = 1;
        Token next_token = get_next_token(lexer);
        return next_token;
    }
    
    if (c == '/') {
        int peek = lexer_read_char(lexer);
        if (peek == '/') {
            while ((c = lexer_read_char(lexer)) != '\n' && c != EOF) {
                lexer->current_column++;
            }
            if (c == '\n') {
                lexer->current_line++;
                lexer->current_column = 1;
            }
            return get_next_token(lexer);
        } else if (peek == '*') {
            int prev_c = '*';
            while ((c = lexer_read_char(lexer)) != EOF) {
                if (prev_c == '*' && c == '/') {
                    lexer->current_column++;
                    return get_next_token(lexer);
                }
                if (c == '\n') {
                    lexer->current_line++;
                    lexer->current_column = 1;
                } else {
                    lexer->current_column++;
                }
                prev_c = c;
            }
            lexer_add_error(lexer, lexer->current_line, lexer->current_column, ERROR_UNTERMINATED_COMMENT, "Unterminated comment");
            error_report(ERROR_UNTERMINATED_COMMENT, "lexer", lexer->current_line, lexer->current_column,
                    "Unterminated comment");
            token.type = TOKEN_ERROR;
            return token;
        } else {
            lexer_unread_char(lexer, peek);
        }
    }
    
    if (c == '"') {
        char* buffer = safe_malloc(1024);
        int pos = 0;
        int start_line = lexer->current_line;
        int start_column = lexer->current_column;
        
        c = lexer_read_char(lexer);
        while (c != '"' && c != EOF) {
            if (c == '\\') {
                c = lexer_read_char(lexer);
                switch (c) {
                    case 'n': buffer[pos++] = '\n'; break;
                    case 't': buffer[pos++] = '\t'; break;
                    case 'r': buffer[pos++] = '\r'; break;
                    case '"': buffer[pos++] = '"'; break;
                    case '\\': buffer[pos++] = '\\'; break;
                    default:
                        lexer_add_error(lexer, lexer->current_line, lexer->current_column, ERROR_INVALID_ESCAPE_SEQUENCE, "Invalid escape sequence");
                        error_report(ERROR_INVALID_ESCAPE_SEQUENCE, "lexer", lexer->current_line, lexer->current_column,
                                "Invalid escape sequence");
                        free(buffer);
                        token.type = TOKEN_ERROR;
                        return token;
                }
            } else {
                buffer[pos++] = (char)c;
            }
            c = lexer_read_char(lexer);
        }
        
        if (c == EOF) {
            lexer_add_error(lexer, start_line, start_column, ERROR_UNTERMINATED_STRING, "Unterminated string");
            error_report(ERROR_UNTERMINATED_STRING, "lexer", start_line, start_column,
                    "Unterminated string");
            free(buffer);
            token.type = TOKEN_ERROR;
            return token;
        }
        
        buffer[pos] = '\0';
        token.type = TOKEN_STRING;
        token.value.str_value = buffer;
        lexer->current_column++;
        return token;
    }
    
    if (c == '\'') {
        int start_line = lexer->current_line;
        int start_column = lexer->current_column;
        char ch = (char)lexer_read_char(lexer);
        
        if (ch == '\\') {
            ch = (char)lexer_read_char(lexer);
            switch (ch) {
                case 'n': ch = '\n'; break;
                case 't': ch = '\t'; break;
                case 'r': ch = '\r'; break;
                case '\'': ch = '\''; break;
                case '\\': ch = '\\'; break;
                case '0': ch = '\0'; break;
                default:
                    lexer_add_error(lexer, lexer->current_line, lexer->current_column, ERROR_INVALID_ESCAPE_SEQUENCE, "Invalid escape sequence in character literal");
                    error_report(ERROR_INVALID_ESCAPE_SEQUENCE, "lexer", lexer->current_line, lexer->current_column,
                            "Invalid escape sequence in character literal");
                    token.type = TOKEN_ERROR;
                    return token;
            }
        }
        
        int closing = lexer_read_char(lexer);
        if (closing != '\'') {
            lexer_add_error(lexer, start_line, start_column, ERROR_UNTERMINATED_STRING, "Unterminated character literal");
            error_report(ERROR_UNTERMINATED_STRING, "lexer", start_line, start_column,
                    "Unterminated character literal");
            token.type = TOKEN_ERROR;
            return token;
        }
        
        token.type = TOKEN_CHAR;
        token.value.int_value = (int)ch;
        lexer->current_column++;
        return token;
    }
    
    if (isalpha(c) || c == '_') {
        char buffer[MAX_IDENTIFIER_LENGTH + 1];
        int pos = 0;
        int actual_length = 0;
        
        while (isalnum(c) || c == '_') {
            if (pos < MAX_IDENTIFIER_LENGTH) {
                buffer[pos++] = (char)c;
            }
            actual_length++;
            lexer->current_column++;
            c = lexer_read_char(lexer);
        }
        
        if (c != EOF) {
            lexer_unread_char(lexer, c);
        }
        
        buffer[pos] = '\0';
        
        if (actual_length > MAX_IDENTIFIER_LENGTH) {
            lexer_add_error(lexer, token.line, token.column, ERROR_IDENTIFIER_TOO_LONG, "Identifier too long");
            error_report(ERROR_IDENTIFIER_TOO_LONG, "lexer", token.line, token.column,
                    "Identifier too long");
            token.type = TOKEN_ERROR;
            return token;
        }
        
        token.type = check_keyword(buffer);
        if (token.type == TOKEN_IDENTIFIER) {
            token.value.str_value = strdup(buffer);
        }
        
        return token;
    }
    
    if (isdigit(c) || c == '.') {
        char buffer[MAX_IDENTIFIER_LENGTH + 1];
        int pos = 0;
        int has_decimal = (c == '.');
        int start_line = lexer->current_line;
        int start_column = lexer->current_column;
        
        while (isdigit(c) || c == '.') {
            if (c == '.') {
                if (has_decimal) {
                    lexer_add_error(lexer, start_line, start_column, ERROR_INVALID_NUMBER, "Invalid number format");
                    error_report(ERROR_INVALID_NUMBER, "lexer", start_line, start_column,
                            "Invalid number format");
                    token.type = TOKEN_ERROR;
                    return token;
                }
                has_decimal = 1;
            }
            if (pos < MAX_IDENTIFIER_LENGTH) {
                buffer[pos++] = (char)c;
            }
            lexer->current_column++;
            c = lexer_read_char(lexer);
        }
        
        if (c != EOF) {
            lexer_unread_char(lexer, c);
        }
        
        buffer[pos] = '\0';
        
        if (has_decimal) {
            token.type = TOKEN_FLOAT;
            token.value.float_value = atof(buffer);
        } else {
            token.type = TOKEN_INTEGER;
            token.value.int_value = atoi(buffer);
        }
        
        return token;
    }
    
    int peek;
    switch (c) {
        case '=':
            peek = lexer_read_char(lexer);
            if (peek == '=') {
                lexer->current_column++;
                token.type = TOKEN_COMPARISON_EQUAL;
            } else {
                lexer_unread_char(lexer, peek);
                token.type = TOKEN_OPERATOR_ASSIGN;
            }
            break;
        case '+':
            peek = lexer_read_char(lexer);
            if (peek == '=') {
                lexer->current_column++;
                token.type = TOKEN_OPERATOR_PLUS_ASSIGN;
            } else if (peek == '+') {
                lexer->current_column++;
                token.type = TOKEN_OPERATOR_INCREMENT;
            } else {
                lexer_unread_char(lexer, peek);
                token.type = TOKEN_OPERATOR_PLUS;
            }
            break;
        case '-':
            peek = lexer_read_char(lexer);
            if (peek == '=') {
                lexer->current_column++;
                token.type = TOKEN_OPERATOR_MINUS_ASSIGN;
            } else if (peek == '-') {
                lexer->current_column++;
                token.type = TOKEN_OPERATOR_DECREMENT;
            } else {
                lexer_unread_char(lexer, peek);
                token.type = TOKEN_OPERATOR_MINUS;
            }
            break;
        case '*':
            peek = lexer_read_char(lexer);
            if (peek == '=') {
                lexer->current_column++;
                token.type = TOKEN_OPERATOR_MULTIPLY_ASSIGN;
            } else {
                lexer_unread_char(lexer, peek);
                token.type = TOKEN_OPERATOR_MULTIPLY;
            }
            break;
        case '/':
            peek = lexer_read_char(lexer);
            if (peek == '=') {
                lexer->current_column++;
                token.type = TOKEN_OPERATOR_DIVIDE_ASSIGN;
            } else {
                lexer_unread_char(lexer, peek);
                token.type = TOKEN_OPERATOR_DIVIDE;
            }
            break;
        case '%':
            peek = lexer_read_char(lexer);
            if (peek == '=') {
                lexer->current_column++;
                token.type = TOKEN_OPERATOR_MOD_ASSIGN;
            } else {
                lexer_unread_char(lexer, peek);
                token.type = TOKEN_OPERATOR_MOD;
            }
            break;
        case '!':
            peek = lexer_read_char(lexer);
            if (peek == '=') {
                lexer->current_column++;
                token.type = TOKEN_COMPARISON_NOT_EQUAL;
            } else {
                lexer_unread_char(lexer, peek);
                token.type = TOKEN_LOGICAL_NOT;
            }
            break;
        case '<':
            peek = lexer_read_char(lexer);
            if (peek == '=') {
                lexer->current_column++;
                token.type = TOKEN_COMPARISON_LESS_EQUAL;
            } else {
                lexer_unread_char(lexer, peek);
                token.type = TOKEN_COMPARISON_LESS;
            }
            break;
        case '>':
            peek = lexer_read_char(lexer);
            if (peek == '=') {
                lexer->current_column++;
                token.type = TOKEN_COMPARISON_GREATER_EQUAL;
            } else {
                lexer_unread_char(lexer, peek);
                token.type = TOKEN_COMPARISON_GREATER;
            }
            break;
        case '&':
            peek = lexer_read_char(lexer);
            if (peek == '&') {
                lexer->current_column++;
                token.type = TOKEN_LOGICAL_AND;
            } else {
                lexer_unread_char(lexer, peek);
                error_report(ERROR_UNEXPECTED_CHAR, "lexer", token.line, token.column,
                        "Unexpected character '&'");
                token.type = TOKEN_ERROR;
            }
            break;
        case '|':
            peek = lexer_read_char(lexer);
            if (peek == '|') {
                lexer->current_column++;
                token.type = TOKEN_LOGICAL_OR;
            } else {
                lexer_unread_char(lexer, peek);
                error_report(ERROR_UNEXPECTED_CHAR, "lexer", token.line, token.column,
                        "Unexpected character '|'");
                token.type = TOKEN_ERROR;
            }
            break;
        case ';': token.type = TOKEN_SEMICOLON; break;
        case ',': token.type = TOKEN_COMMA; break;
        case '.': token.type = TOKEN_DOT; break;
        case ':': token.type = TOKEN_COLON; break;
        case '?': token.type = TOKEN_CONDITIONAL; break;
        case '(': token.type = TOKEN_PARENTHESIS_OPEN; break;
        case ')': token.type = TOKEN_PARENTHESIS_CLOSE; break;
        case '{': token.type = TOKEN_BRACE_OPEN; break;
        case '}': token.type = TOKEN_BRACE_CLOSE; break;
        case '[': token.type = TOKEN_BRACKET_OPEN; break;
        case ']': token.type = TOKEN_BRACKET_CLOSE; break;
        default: {
            lexer_add_error(lexer, token.line, token.column, ERROR_UNEXPECTED_CHAR, "Unexpected character");
            error_report(ERROR_UNEXPECTED_CHAR, "lexer", token.line, token.column,
                    "Unexpected character");
            token.type = TOKEN_ERROR;
            break;
        }
    }
    
    lexer->current_column++;
    return token;
}

Token peek_token(Lexer* lexer) {
    // 保存文件位置
    long saved_pos = ftell(lexer->input_file);
    // 保存当前状态
    int saved_line = lexer->current_line;
    int saved_column = lexer->current_column;
    
    // 获取下一个 token
    Token token = get_next_token(lexer);
    
    // 恢复文件位置
    fseek(lexer->input_file, saved_pos, SEEK_SET);
    // 恢复状态（不消费 token，实现真正的预览）
    lexer->current_line = saved_line;
    lexer->current_column = saved_column;
    
    return token;
}

const char* token_type_to_string(TokenType type) {
    static const char* names[] = {
        "TOKEN_EOF", "TOKEN_IDENTIFIER", "TOKEN_INTEGER", "TOKEN_FLOAT",
        "TOKEN_STRING", "TOKEN_CHAR",
        "TOKEN_KEYWORD_INT", "TOKEN_KEYWORD_FLOAT", "TOKEN_KEYWORD_VOID",
        "TOKEN_KEYWORD_CHAR",
        "TOKEN_KEYWORD_IF", "TOKEN_KEYWORD_ELSE", "TOKEN_KEYWORD_WHILE",
        "TOKEN_KEYWORD_RETURN", "TOKEN_KEYWORD_BREAK", "TOKEN_KEYWORD_CONTINUE",
        "TOKEN_KEYWORD_FOR", "TOKEN_KEYWORD_DO",
        "TOKEN_KEYWORD_SWITCH", "TOKEN_KEYWORD_CASE", "TOKEN_KEYWORD_DEFAULT",
        "TOKEN_KEYWORD_STRUCT", "TOKEN_KEYWORD_UNION", "TOKEN_KEYWORD_TYPEDEF",
        "TOKEN_KEYWORD_STATIC", "TOKEN_KEYWORD_EXTERN", "TOKEN_KEYWORD_CONST",
        "TOKEN_KEYWORD_READ", "TOKEN_KEYWORD_WRITE",
        "TOKEN_OPERATOR_ASSIGN",
        "TOKEN_OPERATOR_PLUS", "TOKEN_OPERATOR_MINUS", "TOKEN_OPERATOR_MULTIPLY",
        "TOKEN_OPERATOR_DIVIDE", "TOKEN_OPERATOR_MOD", "TOKEN_OPERATOR_PLUS_ASSIGN",
        "TOKEN_OPERATOR_MINUS_ASSIGN", "TOKEN_OPERATOR_MULTIPLY_ASSIGN",
        "TOKEN_OPERATOR_DIVIDE_ASSIGN", "TOKEN_OPERATOR_MOD_ASSIGN",
        "TOKEN_OPERATOR_INCREMENT", "TOKEN_OPERATOR_DECREMENT",
        "TOKEN_COMPARISON_EQUAL", "TOKEN_COMPARISON_NOT_EQUAL",
        "TOKEN_COMPARISON_LESS", "TOKEN_COMPARISON_GREATER",
        "TOKEN_COMPARISON_LESS_EQUAL", "TOKEN_COMPARISON_GREATER_EQUAL",
        "TOKEN_LOGICAL_AND", "TOKEN_LOGICAL_OR", "TOKEN_LOGICAL_NOT",
        "TOKEN_CONDITIONAL",
        "TOKEN_SEMICOLON", "TOKEN_COMMA", "TOKEN_DOT", "TOKEN_COLON",
        "TOKEN_PARENTHESIS_OPEN", "TOKEN_PARENTHESIS_CLOSE",
        "TOKEN_BRACE_OPEN", "TOKEN_BRACE_CLOSE",
        "TOKEN_BRACKET_OPEN", "TOKEN_BRACKET_CLOSE", "TOKEN_ERROR"
    };
    
    if (type >= 0 && type < (int)(sizeof(names) / sizeof(names[0]))) {
        return names[type];
    }
    return "TOKEN_UNKNOWN";
}

const char* get_error_message(ErrorCode code) {
    static const char* error_messages[] = {
        "No error",
        "Unexpected character",
        "Invalid number format",
        "Unterminated string",
        "Unterminated comment",
        "Out of memory",
        "Identifier too long",
        "Invalid escape sequence"
    };
    
    if (code >= 0 && code < (int)(sizeof(error_messages) / sizeof(error_messages[0]))) {
        return error_messages[code];
    }
    return "Unknown error";
}

void error_report(ErrorCode code, const char* file, int line, int column, const char* message) {
    fprintf(stderr, ERROR_OUTPUT_FORMAT, file, line, column, code, message);
}