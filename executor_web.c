#include "executor_web.h"
#include "executor.h"
#include "formatter.h"
#include "lexer.h"
#include "parser.h"
#include "ast.h"
#include "common.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

EMSCRIPTEN_KEEPALIVE
char* execute_source(const char* source_code) {
    return execute_source_with_input(source_code, "");
}

EMSCRIPTEN_KEEPALIVE
char* execute_source_with_input(const char* source_code, const char* input) {
    if (source_code == NULL || source_code[0] == '\0') {
        return safe_strdup(
            "{\"success\":false,\"output\":\"\",\"step_count\":0,"
            "\"steps\":[],\"errors\":[{\"line\":0,\"column\":0,"
            "\"message\":\"Empty source code\"}],\"return_value\":"
            "{\"type\":\"undefined\",\"value\":\"undefined\"}}");
    }

    /* write source to temp file */
    const char* temp_path = "__temp_exec_source.c";
    FILE* temp_file = fopen(temp_path, "w");
    if (!temp_file) {
        return safe_strdup(
            "{\"success\":false,\"output\":\"\",\"step_count\":0,"
            "\"steps\":[],\"errors\":[{\"line\":0,\"column\":0,"
            "\"message\":\"Cannot create temporary file\"}],"
            "\"return_value\":{\"type\":\"undefined\",\"value\":\"undefined\"}}");
    }
    fputs(source_code, temp_file);
    fclose(temp_file);

    /* lexing */
    Lexer* lexer = lexer_create(temp_path);
    if (!lexer) {
        remove(temp_path);
        return safe_strdup(
            "{\"success\":false,\"output\":\"\",\"step_count\":0,"
            "\"steps\":[],\"errors\":[{\"line\":0,\"column\":0,"
            "\"message\":\"Cannot create lexer\"}],"
            "\"return_value\":{\"type\":\"undefined\",\"value\":\"undefined\"}}");
    }

    /* parsing */
    Parser* parser = parser_create(lexer);
    if (!parser) {
        lexer_destroy(lexer);
        remove(temp_path);
        return safe_strdup(
            "{\"success\":false,\"output\":\"\",\"step_count\":0,"
            "\"steps\":[],\"errors\":[{\"line\":0,\"column\":0,"
            "\"message\":\"Cannot create parser\"}],"
            "\"return_value\":{\"type\":\"undefined\",\"value\":\"undefined\"}}");
    }

    ASTNode* program = parser_parse(parser);

    /* execute */
    ExecutionResult* exec_result = execute_program_with_input(program, input);
    char* json = execution_result_to_json(exec_result);

    /* cleanup */
    execution_result_destroy(exec_result);
    ast_destroy(program);
    parser_destroy(parser);
    lexer_destroy(lexer);
    remove(temp_path);

    return json;
}

EMSCRIPTEN_KEEPALIVE
void free_execute_json(char* result) {
    if (result) {
        free(result);
    }
}

EMSCRIPTEN_KEEPALIVE
char* format_source(const char* source_code) {
    if (source_code == NULL || source_code[0] == '\0') {
        return safe_strdup("{\"formatted\":\"\"}");
    }

    const char* temp_path = "__temp_format_source.c";
    FILE* temp_file = fopen(temp_path, "w");
    if (!temp_file) {
        return safe_strdup("{\"formatted\":\"\"}");
    }
    fputs(source_code, temp_file);
    fclose(temp_file);

    Lexer* lexer = lexer_create(temp_path);
    if (!lexer) {
        remove(temp_path);
        return safe_strdup("{\"formatted\":\"\"}");
    }

    Parser* parser = parser_create(lexer);
    if (!parser) {
        lexer_destroy(lexer);
        remove(temp_path);
        return safe_strdup("{\"formatted\":\"\"}");
    }

    ASTNode* program = parser_parse(parser);
    char* json = format_ast_to_json(program);

    ast_destroy(program);
    parser_destroy(parser);
    lexer_destroy(lexer);
    remove(temp_path);

    return json;
}

EMSCRIPTEN_KEEPALIVE
void free_format_json(char* result) {
    if (result) {
        free(result);
    }
}
