#include "parser.h"
#include "common.h"

#define MAX_NESTING_DEPTH 100

static void parser_advance(Parser* parser);
static void parser_match(Parser* parser, TokenType expected);
static void parser_add_error(Parser* parser, ParseErrorType type, const char* message);
static ASTNode* parse_program(Parser* parser);
static ASTNode* parse_statement_list(Parser* parser);
static ASTNode* parse_statement(Parser* parser);
static ASTNode* parse_expression(Parser* parser);
static ASTNode* parse_assignment_expression(Parser* parser);
static ASTNode* parse_logical_or_expression(Parser* parser);
static ASTNode* parse_logical_and_expression(Parser* parser);
static ASTNode* parse_equality_expression(Parser* parser);
static ASTNode* parse_relational_expression(Parser* parser);
static ASTNode* parse_additive_expression(Parser* parser);
static ASTNode* parse_multiplicative_expression(Parser* parser);
static ASTNode* parse_unary_expression(Parser* parser);
static ASTNode* parse_primary_expression(Parser* parser);

const char* parse_error_type_to_string(ParseErrorType type) {
    switch (type) {
        case PARSE_ERROR_NONE: return "No error";
        case PARSE_ERROR_UNEXPECTED_TOKEN: return "Unexpected token";
        case PARSE_ERROR_EXPECTED_TOKEN: return "Expected token";
        case PARSE_ERROR_UNBALANCED_BRACES: return "Unbalanced braces";
        case PARSE_ERROR_UNEXPECTED_EOF: return "Unexpected end of file";
        case PARSE_ERROR_NESTING_TOO_DEEP: return "Nesting too deep";
        default: return "Unknown error";
    }
}

Parser* parser_create(Lexer* lexer) {
    Parser* parser = (Parser*)safe_malloc(sizeof(Parser));
    parser->lexer = lexer;
    parser->current_token = get_next_token(lexer);
    parser->errors_count = 0;
    parser->max_depth = MAX_NESTING_DEPTH;
    parser->current_depth = 0;
    parser->errors = NULL;
    return parser;
}

void parser_destroy(Parser* parser) {
    if (!parser) return;
    
    ParseErrorInfo* error = parser->errors;
    while (error != NULL) {
        ParseErrorInfo* next = error->next;
        if (error->message) {
            free((void*)error->message);
        }
        free(error);
        error = next;
    }
    
    free(parser);
}

ParseErrorInfo* parser_get_errors(Parser* parser) {
    return parser ? parser->errors : NULL;
}

static void parser_add_error(Parser* parser, ParseErrorType type, const char* message) {
    ParseErrorInfo* error = (ParseErrorInfo*)safe_malloc(sizeof(ParseErrorInfo));
    error->line = parser->current_token.line;
    error->column = parser->current_token.column;
    error->type = type;
    error->message = safe_strdup(message);
    error->next = NULL;
    
    if (parser->errors == NULL) {
        parser->errors = error;
    } else {
        ParseErrorInfo* last = parser->errors;
        while (last->next != NULL) {
            last = last->next;
        }
        last->next = error;
    }
    
    parser->errors_count++;
    
    fprintf(stderr, ERROR_OUTPUT_FORMAT, 
            "parser", 
            error->line, 
            error->column, 
            type, 
            message);
}

static void parser_advance(Parser* parser) {
    if (parser->current_token.type == TOKEN_IDENTIFIER || 
        parser->current_token.type == TOKEN_STRING) {
        free(parser->current_token.value.str_value);
    }
    parser->current_token = get_next_token(parser->lexer);
}

static void parser_match(Parser* parser, TokenType expected) {
    if (parser->current_token.type == expected) {
        parser_advance(parser);
    } else {
        char msg[256];
        snprintf(msg, sizeof(msg), "Expected token %s but got %s", 
                 token_type_to_string(expected), 
                 token_type_to_string(parser->current_token.type));
        parser_add_error(parser, PARSE_ERROR_EXPECTED_TOKEN, msg);
        
        while (parser->current_token.type != TOKEN_EOF && 
               parser->current_token.type != expected) {
            parser_advance(parser);
        }
        
        if (parser->current_token.type == expected) {
            parser_advance(parser);
        }
    }
}

static ASTNode* parse_program(Parser* parser) {
    ASTNode* statements = parse_statement_list(parser);
    ASTNode* program = ast_create_program(statements, parser->current_token.line, parser->current_token.column);
    
    if (parser->current_token.type != TOKEN_EOF) {
        parser_add_error(parser, PARSE_ERROR_UNEXPECTED_TOKEN, 
                        "Unexpected token at end of program");
    }
    
    return program;
}

static ASTNode* parse_statement_list(Parser* parser) {
    if (parser->current_token.type == TOKEN_BRACE_CLOSE || 
        parser->current_token.type == TOKEN_KEYWORD_ELSE ||
        parser->current_token.type == TOKEN_EOF) {
        return NULL;
    }
    
    ASTNode* head = parse_statement(parser);
    if (!head) {
        return parse_statement_list(parser);
    }
    
    ASTNode* tail = parse_statement_list(parser);
    return ast_create_stmt_list(head, tail, parser->current_token.line, parser->current_token.column);
}

static ASTNode* parse_statement(Parser* parser) {
    if (parser->current_depth >= parser->max_depth) {
        parser_add_error(parser, PARSE_ERROR_NESTING_TOO_DEEP, 
                        "Nesting depth exceeded");
        return NULL;
    }
    
    parser->current_depth++;
    ASTNode* stmt = NULL;
    
    switch (parser->current_token.type) {
        case TOKEN_KEYWORD_INT:
        case TOKEN_KEYWORD_FLOAT:
        case TOKEN_KEYWORD_CHAR:
        case TOKEN_KEYWORD_VOID: {
            /* 变量声明: type identifier [= expr]; */
            TokenType var_type = parser->current_token.type;
            parser_advance(parser);
            
            if (parser->current_token.type != TOKEN_IDENTIFIER) {
                parser_add_error(parser, PARSE_ERROR_EXPECTED_TOKEN,
                                "Expected identifier after type specifier");
                while (parser->current_token.type != TOKEN_EOF &&
                       parser->current_token.type != TOKEN_SEMICOLON) {
                    parser_advance(parser);
                }
                if (parser->current_token.type == TOKEN_SEMICOLON) {
                    parser_advance(parser);
                }
                break;
            }
            
            char* id_name = safe_strdup(parser->current_token.value.str_value);
            parser_advance(parser);
            
            ASTNode* initializer = NULL;
            if (parser->current_token.type == TOKEN_OPERATOR_ASSIGN) {
                parser_advance(parser);
                initializer = parse_expression(parser);
            }
            
            if (parser->current_token.type != TOKEN_SEMICOLON) {
                char msg[256];
                snprintf(msg, sizeof(msg), "第 %d 行: 预期 ';', 实际得到 '%s'", 
                         parser->current_token.line,
                         token_type_to_string(parser->current_token.type));
                parser_add_error(parser, PARSE_ERROR_EXPECTED_TOKEN, msg);
                while (parser->current_token.type != TOKEN_EOF && 
                       parser->current_token.type != TOKEN_SEMICOLON) {
                    parser_advance(parser);
                }
                if (parser->current_token.type == TOKEN_SEMICOLON) {
                    parser_advance(parser);
                }
            } else {
                parser_advance(parser);
            }
            stmt = ast_create_decl_stmt(var_type, id_name, initializer,parser->current_token.line,
                                        parser->current_token.column);
            free(id_name);
            break;
        }
        
        case TOKEN_KEYWORD_IF: {
            parser_advance(parser);
            parser_match(parser, TOKEN_PARENTHESIS_OPEN);
            
            ASTNode* condition = parse_expression(parser);
            
            parser_match(parser, TOKEN_PARENTHESIS_CLOSE);
            parser_match(parser, TOKEN_BRACE_OPEN);
            
            ASTNode* then_branch = parse_statement_list(parser);
            
            parser_match(parser, TOKEN_BRACE_CLOSE);
            
            ASTNode* else_branch = NULL;
            if (parser->current_token.type == TOKEN_KEYWORD_ELSE) {
                parser_advance(parser);
                parser_match(parser, TOKEN_BRACE_OPEN);
                else_branch = parse_statement_list(parser);
                parser_match(parser, TOKEN_BRACE_CLOSE);
            }
            
            stmt = ast_create_if_stmt(condition, then_branch, else_branch, parser->current_token.line, parser->current_token.column);
            break;
        }
        
        case TOKEN_KEYWORD_WHILE: {
            parser_advance(parser);
            parser_match(parser, TOKEN_PARENTHESIS_OPEN);
            
            ASTNode* condition = parse_expression(parser);
            
            parser_match(parser, TOKEN_PARENTHESIS_CLOSE);
            parser_match(parser, TOKEN_BRACE_OPEN);
            
            ASTNode* body = parse_statement_list(parser);
            
            parser_match(parser, TOKEN_BRACE_CLOSE);
            
            stmt = ast_create_while_stmt(condition, body, parser->current_token.line, parser->current_token.column);
            break;
        }
        
        case TOKEN_KEYWORD_BREAK: {
            parser_advance(parser);
            parser_match(parser, TOKEN_SEMICOLON);
            stmt = ast_create_break_stmt(parser->current_token.line, parser->current_token.column);
            break;
        }
        
        case TOKEN_KEYWORD_READ: {
            parser_advance(parser);
            if (parser->current_token.type == TOKEN_IDENTIFIER) {
                char* id_name = safe_strdup(parser->current_token.value.str_value);
                parser_advance(parser);
                parser_match(parser, TOKEN_SEMICOLON);
                stmt = ast_create_read_stmt(id_name, parser->current_token.line, parser->current_token.column);
            } else {
                parser_add_error(parser, PARSE_ERROR_EXPECTED_TOKEN, 
                                "Expected identifier after read");
                while (parser->current_token.type != TOKEN_EOF && 
                       parser->current_token.type != TOKEN_SEMICOLON) {
                    parser_advance(parser);
                }
                if (parser->current_token.type == TOKEN_SEMICOLON) {
                    parser_advance(parser);
                }
            }
            break;
        }
        
        case TOKEN_KEYWORD_WRITE: {
            parser_advance(parser);
            ASTNode* expr = parse_expression(parser);
            parser_match(parser, TOKEN_SEMICOLON);
            stmt = ast_create_write_stmt(expr, parser->current_token.line, parser->current_token.column);
            break;
        }
        
        case TOKEN_KEYWORD_CONTINUE: {
            parser_advance(parser);
            parser_match(parser, TOKEN_SEMICOLON);
            stmt = ast_create_continue_stmt(parser->current_token.line, parser->current_token.column);
            break;
        }
        
        case TOKEN_IDENTIFIER: {
            char* id_name = safe_strdup(parser->current_token.value.str_value);
            parser_advance(parser);
            
            if (parser->current_token.type == TOKEN_OPERATOR_ASSIGN) {
                parser_advance(parser);
                ASTNode* expr = parse_expression(parser);
                
                if (parser->current_token.type != TOKEN_SEMICOLON) {
                    char msg[256];
                    snprintf(msg, sizeof(msg), "第 %d 行: 预期 ';', 实际得到 '%s'", 
                             parser->current_token.line,
                             token_type_to_string(parser->current_token.type));
                    parser_add_error(parser, PARSE_ERROR_EXPECTED_TOKEN, msg);
                    while (parser->current_token.type != TOKEN_EOF && 
                           parser->current_token.type != TOKEN_SEMICOLON) {
                        parser_advance(parser);
                    }
                    if (parser->current_token.type == TOKEN_SEMICOLON) {
                        parser_advance(parser);
                    }
                } else {
                    parser_advance(parser);
                }
                
                stmt = ast_create_assign_stmt(id_name, expr, parser->current_token.line, parser->current_token.column);
            } else {
                parser_add_error(parser, PARSE_ERROR_UNEXPECTED_TOKEN, 
                                "Expected '=' after identifier");
                free(id_name);
                while (parser->current_token.type != TOKEN_EOF && 
                       parser->current_token.type != TOKEN_SEMICOLON) {
                    parser_advance(parser);
                }
                if (parser->current_token.type == TOKEN_SEMICOLON) {
                    parser_advance(parser);
                }
            }
            break;
        }
        
        case TOKEN_KEYWORD_RETURN: {
            parser_advance(parser);
            ASTNode* expr = parse_expression(parser);
            parser_match(parser, TOKEN_SEMICOLON);
            stmt = ast_create_return_stmt(expr, parser->current_token.line, parser->current_token.column);
            break;
        }
        
        case TOKEN_BRACE_OPEN: {
            parser_advance(parser);
            ASTNode* stmts = parse_statement_list(parser);
            parser_match(parser, TOKEN_BRACE_CLOSE);
            stmt = ast_create_stmt_list(stmts, NULL, parser->current_token.line, parser->current_token.column);
            break;
        }
        
        default: {
            if (parser->current_token.type != TOKEN_EOF && 
                parser->current_token.type != TOKEN_BRACE_CLOSE &&
                parser->current_token.type != TOKEN_KEYWORD_ELSE) {
                char msg[256];
                snprintf(msg, sizeof(msg), "Unexpected token '%s' in statement",
                         token_type_to_string(parser->current_token.type));
                parser_add_error(parser, PARSE_ERROR_UNEXPECTED_TOKEN, msg);
                
                while (parser->current_token.type != TOKEN_EOF && 
                       parser->current_token.type != TOKEN_SEMICOLON &&
                       parser->current_token.type != TOKEN_BRACE_CLOSE &&
                       parser->current_token.type != TOKEN_KEYWORD_ELSE) {
                    parser_advance(parser);
                }
                
                if (parser->current_token.type == TOKEN_SEMICOLON) {
                    parser_advance(parser);
                }
            }
            break;
        }
    }
    
    parser->current_depth--;
    return stmt;
}

static ASTNode* parse_expression(Parser* parser) {
    return parse_assignment_expression(parser);
}

static ASTNode* parse_assignment_expression(Parser* parser) {
    ASTNode* left = parse_logical_or_expression(parser);
    
    if (parser->current_token.type == TOKEN_OPERATOR_ASSIGN) {
        parser_advance(parser);
        ASTNode* right = parse_assignment_expression(parser);
        return ast_create_binary_expr(TOKEN_OPERATOR_ASSIGN, left, right, parser->current_token.line, parser->current_token.column);
    }
    
    return left;
}

static ASTNode* parse_logical_or_expression(Parser* parser) {
    ASTNode* left = parse_logical_and_expression(parser);
    
    while (parser->current_token.type == TOKEN_LOGICAL_OR) {
        int op = parser->current_token.type;
        parser_advance(parser);
        ASTNode* right = parse_logical_and_expression(parser);
        left = ast_create_binary_expr(op, left, right, parser->current_token.line, parser->current_token.column);
    }
    
    return left;
}

static ASTNode* parse_logical_and_expression(Parser* parser) {
    ASTNode* left = parse_equality_expression(parser);
    
    while (parser->current_token.type == TOKEN_LOGICAL_AND) {
        int op = parser->current_token.type;
        parser_advance(parser);
        ASTNode* right = parse_equality_expression(parser);
        left = ast_create_binary_expr(op, left, right, parser->current_token.line, parser->current_token.column);
    }
    
    return left;
}

static ASTNode* parse_equality_expression(Parser* parser) {
    ASTNode* left = parse_relational_expression(parser);
    
    while (parser->current_token.type == TOKEN_COMPARISON_EQUAL || 
           parser->current_token.type == TOKEN_COMPARISON_NOT_EQUAL) {
        int op = parser->current_token.type;
        parser_advance(parser);
        ASTNode* right = parse_relational_expression(parser);
        left = ast_create_binary_expr(op, left, right, parser->current_token.line, parser->current_token.column);
    }
    
    return left;
}

static ASTNode* parse_relational_expression(Parser* parser) {
    ASTNode* left = parse_additive_expression(parser);
    
    while (parser->current_token.type == TOKEN_COMPARISON_LESS || 
           parser->current_token.type == TOKEN_COMPARISON_GREATER ||
           parser->current_token.type == TOKEN_COMPARISON_LESS_EQUAL ||
           parser->current_token.type == TOKEN_COMPARISON_GREATER_EQUAL) {
        int op = parser->current_token.type;
        parser_advance(parser);
        ASTNode* right = parse_additive_expression(parser);
        left = ast_create_binary_expr(op, left, right, parser->current_token.line, parser->current_token.column);
    }
    
    return left;
}

static ASTNode* parse_additive_expression(Parser* parser) {
    ASTNode* left = parse_multiplicative_expression(parser);
    
    while (parser->current_token.type == TOKEN_OPERATOR_PLUS || 
           parser->current_token.type == TOKEN_OPERATOR_MINUS) {
        int op = parser->current_token.type;
        parser_advance(parser);
        ASTNode* right = parse_multiplicative_expression(parser);
        left = ast_create_binary_expr(op, left, right, parser->current_token.line, parser->current_token.column);
    }
    
    return left;
}

static ASTNode* parse_multiplicative_expression(Parser* parser) {
    ASTNode* left = parse_unary_expression(parser);
    
    while (parser->current_token.type == TOKEN_OPERATOR_MULTIPLY || 
           parser->current_token.type == TOKEN_OPERATOR_DIVIDE ||
           parser->current_token.type == TOKEN_OPERATOR_MOD) {
        int op = parser->current_token.type;
        parser_advance(parser);
        ASTNode* right = parse_unary_expression(parser);
        left = ast_create_binary_expr(op, left, right, parser->current_token.line, parser->current_token.column);
    }
    
    return left;
}

static ASTNode* parse_unary_expression(Parser* parser) {
    if (parser->current_token.type == TOKEN_OPERATOR_MINUS || 
        parser->current_token.type == TOKEN_LOGICAL_NOT) {
        int op = parser->current_token.type;
        parser_advance(parser);
        ASTNode* operand = parse_unary_expression(parser);
        return ast_create_unary_expr(op, operand, parser->current_token.line, parser->current_token.column);
    }
    
    return parse_primary_expression(parser);
}

static ASTNode* parse_primary_expression(Parser* parser) {
    ASTNode* node = NULL;
    
    switch (parser->current_token.type) {
        case TOKEN_INTEGER: {
            node = ast_create_literal_expr(TOKEN_INTEGER, parser->current_token.line, parser->current_token.column, parser->current_token.value.int_value);
            parser_advance(parser);
            break;
        }
        
        case TOKEN_FLOAT: {
            node = ast_create_literal_expr(TOKEN_FLOAT, parser->current_token.line, parser->current_token.column, parser->current_token.value.int_value);
            parser_advance(parser);
            break;
        }
        
        case TOKEN_STRING: {
            node = ast_create_literal_expr(TOKEN_STRING, parser->current_token.line, parser->current_token.column, parser->current_token.value.int_value);
            parser_advance(parser);
            break;
        }
        
        case TOKEN_CHAR: {
            node = ast_create_literal_expr(TOKEN_CHAR, (char)parser->current_token.value.int_value, parser->current_token.line, parser->current_token.column);
            parser_advance(parser);
            break;
        }
        
        case TOKEN_IDENTIFIER: {
            node = ast_create_identifier_expr(parser->current_token.value.str_value, parser->current_token.line, parser->current_token.column);
            parser_advance(parser);
            break;
        }
        
        case TOKEN_PARENTHESIS_OPEN: {
            parser_advance(parser);
            node = parse_expression(parser);
            
            if (parser->current_token.type != TOKEN_PARENTHESIS_CLOSE) {
                char msg[256];
                snprintf(msg, sizeof(msg), "第 %d 行: 预期 ')', 实际得到 '%s'", 
                         parser->current_token.line,
                         token_type_to_string(parser->current_token.type));
                parser_add_error(parser, PARSE_ERROR_EXPECTED_TOKEN, msg);
                while (parser->current_token.type != TOKEN_EOF && 
                       parser->current_token.type != TOKEN_PARENTHESIS_CLOSE) {
                    parser_advance(parser);
                }
                if (parser->current_token.type == TOKEN_PARENTHESIS_CLOSE) {
                    parser_advance(parser);
                }
            } else {
                parser_advance(parser);
            }
            break;
        }
        
        default: {
            char msg[256];
            snprintf(msg, sizeof(msg), "Unexpected token '%s' in expression",
                     token_type_to_string(parser->current_token.type));
            parser_add_error(parser, PARSE_ERROR_UNEXPECTED_TOKEN, msg);
            parser_advance(parser);
            break;
        }
    }
    
    return node;
}

ASTNode* parser_parse(Parser* parser) {
    return parse_program(parser);
}