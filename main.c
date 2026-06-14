#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lexer.h"
#include "parser.h"
#include "ast.h"
#include "semantic.h"
#include "executor.h"
#include "formatter.h"

static void print_usage(const char* program_name) {
    printf("Usage: %s <input_file> [--lex|--parse|--json|--semantic|--full-json|--execute|--execute-json|--format|--format-json]\n", program_name);
    printf("Options:\n");
    printf("  --lex           Perform lexical analysis only\n");
    printf("  --parse         Perform syntax analysis and print AST (default)\n");
    printf("  --json          Output AST as JSON\n");
    printf("  --semantic      Output symbol table and semantic errors as JSON\n");
    printf("  --full-json     Output both AST JSON and semantic JSON\n");
    printf("  --execute       Execute the program and print results\n");
    printf("  --execute-json  Execute the program and output results as JSON\n");
    printf("  --format        Format the source code and print it\n");
    printf("  --format-json   Format the source code and output as JSON\n");
}

static void print_token(const Token* token) {
    printf("[%d:%d] %s", token->line, token->column, token_type_to_string(token->type));
    
    switch (token->type) {
        case TOKEN_IDENTIFIER:
            printf(" '%s'", token->value.str_value);
            break;
        case TOKEN_STRING:
            printf(" \"%s\"", token->value.str_value);
            break;
        case TOKEN_CHAR:
            printf(" '%c'", (char)token->value.int_value);
            break;
        case TOKEN_INTEGER:
            printf(" %d", token->value.int_value);
            break;
        case TOKEN_FLOAT:
            printf(" %.6f", token->value.float_value);
            break;
        default:
            break;
    }
    printf("\n");
}

int main(int argc, char* argv[]) {
    if (argc < 2 || argc > 3) {
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }
    
    const char* input_file = argv[1];
    int mode = 1;
    
    if (argc == 3) {
        if (strcmp(argv[2], "--lex") == 0) {
            mode = 0;
        } else if (strcmp(argv[2], "--parse") == 0) {
            mode = 1;
        } else if (strcmp(argv[2], "--json") == 0) {
            mode = 2;
        } else if (strcmp(argv[2], "--semantic") == 0 || strcmp(argv[2], "--sem") == 0) {
            mode = 3;
        } else if (strcmp(argv[2], "--full-json") == 0) {
            mode = 4;
        } else if (strcmp(argv[2], "--execute") == 0 || strcmp(argv[2], "--exec") == 0) {
            mode = 5;
        } else if (strcmp(argv[2], "--execute-json") == 0) {
            mode = 6;
        } else if (strcmp(argv[2], "--format") == 0) {
            mode = 7;
        } else if (strcmp(argv[2], "--format-json") == 0) {
            mode = 8;
        } else {
            print_usage(argv[0]);
            return EXIT_FAILURE;
        }
    }
    
    Lexer* lexer = lexer_create(input_file);
    if (!lexer) {
        fprintf(stderr, "Failed to create lexer\n");
        return EXIT_FAILURE;
    }
    
    if (mode == 0) {
        printf("=== Lexical Analysis Results ===\n");
        
        Token token;
        do {
            token = get_next_token(lexer);
            print_token(&token);
            if ((token.type == TOKEN_IDENTIFIER || token.type == TOKEN_STRING) && token.value.str_value) {
                free(token.value.str_value);
            }
        } while (token.type != TOKEN_EOF && token.type != TOKEN_ERROR);
        
        lexer_destroy(lexer);
        return EXIT_SUCCESS;
    }
    
    Parser* parser = parser_create(lexer);
    if (!parser) {
        fprintf(stderr, "Failed to create parser\n");
        lexer_destroy(lexer);
        return EXIT_FAILURE;
    }
    
    ASTNode* program = parser_parse(parser);
    
    if (mode == 1) {
        printf("=== Syntax Analysis Results ===\n");
    }

    if (parser->errors_count > 0 && mode == 1) {
        printf("\n=== Parsing Errors ===\n");
        ParseErrorInfo* error = parser_get_errors(parser);
        while (error != NULL) {
            printf("[%d:%d] Error %d (%s): %s\n", 
                   error->line, 
                   error->column, 
                   error->type,
                   parse_error_type_to_string(error->type),
                   error->message);
            error = error->next;
        }
    }
    
    if (mode == 1) {
        ast_print(program, 0);
    } else if (mode == 2) {
        char* json = ast_to_json(program);
        if (json) {
            printf("%s\n", json);
            free(json);
        }
    } else if (mode == 3) {
        SemanticResult* result = semantic_analyze(program);
        char* json = semantic_result_to_json(result);
        printf("%s\n", json);
        free(json);
        semantic_result_destroy(result);
    } else if (mode == 4) {
        SemanticResult* result = semantic_analyze(program);
        char* ast_json = ast_to_json(program);
        char* sem_json = semantic_result_to_json(result);
        printf("{\"ast\":%s,\"semantic\":%s}\n", ast_json ? ast_json : "null", sem_json ? sem_json : "null");
        free(ast_json);
        free(sem_json);
        semantic_result_destroy(result);
    } else if (mode == 5) {
        ExecutionResult* result = execute_program(program);
        execution_result_print(result);
        execution_result_destroy(result);
    } else if (mode == 6) {
        ExecutionResult* result = execute_program(program);
        char* json = execution_result_to_json(result);
        printf("%s\n", json);
        free(json);
        execution_result_destroy(result);
    } else if (mode == 7) {
        char* formatted = format_ast(program);
        printf("%s", formatted);
        free(formatted);
    } else if (mode == 8) {
        char* json = format_ast_to_json(program);
        printf("%s\n", json);
        free(json);
    }
    
    ast_destroy(program);
    parser_destroy(parser);
    lexer_destroy(lexer);
    
    return EXIT_SUCCESS;
}
