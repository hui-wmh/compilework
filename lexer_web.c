#include "lexer_web.h"
#include "lexer.h"
#include "parser.h"
#include "ast.h"
#include "semantic.h"
#include "symtab.h"
#include "common.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

// Token 统计结构体
typedef struct {
    int total_count;
    int keyword_count;
    int identifier_count;
    int integer_count;
    int float_count;
    int string_count;
    int char_count;
    int operator_count;
    int separator_count;
} TokenStats;

// 错误信息结构体
typedef struct ErrorNode {
    int line;
    int column;
    int error_code;
    char* message;
    struct ErrorNode* next;
} ErrorNode;

// Token 节点结构体
typedef struct TokenNode {
    int line;
    int column;
    TokenType type;
    char* value;
    struct TokenNode* next;
} TokenNode;

// 分析结果结构体
typedef struct {
    TokenNode* tokens;
    TokenStats stats;
    ErrorNode* errors;
} AnalysisResult;

// 初始化统计
static void init_stats(TokenStats* stats) {
    memset(stats, 0, sizeof(TokenStats));
}

// 更新统计
static void update_stats(TokenStats* stats, TokenType type) {
    stats->total_count++;
    if (type >= TOKEN_KEYWORD_INT && type <= TOKEN_KEYWORD_WRITE) {
        stats->keyword_count++;
    } else if (type == TOKEN_IDENTIFIER) {
        stats->identifier_count++;
    } else if (type == TOKEN_INTEGER) {
        stats->integer_count++;
    } else if (type == TOKEN_FLOAT) {
        stats->float_count++;
    } else if (type == TOKEN_STRING) {
        stats->string_count++;
    } else if (type == TOKEN_CHAR) {
        stats->char_count++;
    } else if (type >= TOKEN_OPERATOR_ASSIGN && type <= TOKEN_LOGICAL_NOT) {
        stats->operator_count++;
    } else if (type >= TOKEN_SEMICOLON && type <= TOKEN_BRACKET_CLOSE) {
        stats->separator_count++;
    } else if (type == TOKEN_ERROR) {
        // 错误 token 不归类到任何分类，但会计入总数
    }
}

// 添加 Token
static TokenNode* add_token(TokenNode** head, Token* token) {
    TokenNode* node = safe_malloc(sizeof(TokenNode));
    node->line = token->line;
    node->column = token->column;
    node->type = token->type;
    node->next = NULL;
    
    switch (token->type) {
        case TOKEN_IDENTIFIER:
        case TOKEN_STRING:
            node->value = safe_strdup(token->value.str_value);
            break;
        case TOKEN_CHAR: {
            char buf[3];
            buf[0] = (char)token->value.int_value;
            buf[1] = '\0';
            node->value = safe_strdup(buf);
            break;
        }
        case TOKEN_INTEGER: {
            char buf[20];
            sprintf(buf, "%d", token->value.int_value);
            node->value = safe_strdup(buf);
            break;
        }
        case TOKEN_FLOAT: {
            char buf[30];
            sprintf(buf, "%.6f", token->value.float_value);
            node->value = safe_strdup(buf);
            break;
        }
        case TOKEN_ERROR:
            node->value = safe_strdup("ERROR");
            break;
        default:
            node->value = NULL;
            break;
    }
    
    if (*head == NULL) {
        *head = node;
    } else {
        TokenNode* current = *head;
        while (current->next != NULL) {
            current = current->next;
        }
        current->next = node;
    }
    return node;
}

// 添加错误
static ErrorNode* add_error(ErrorNode** head, int line, int column, int code, const char* message) {
    ErrorNode* node = safe_malloc(sizeof(ErrorNode));
    node->line = line;
    node->column = column;
    node->error_code = code;
    node->message = safe_strdup(message);
    node->next = NULL;
    
    if (*head == NULL) {
        *head = node;
    } else {
        ErrorNode* current = *head;
        while (current->next != NULL) {
            current = current->next;
        }
        current->next = node;
    }
    return node;
}

// 转义 JSON 字符串
static void escape_json_string(const char* input, char* output, int max_len) {
    int i = 0, j = 0;
    while (input[i] != '\0' && j < max_len - 1) {
        switch (input[i]) {
            case '"': output[j++] = '\\'; output[j++] = '"'; break;
            case '\\': output[j++] = '\\'; output[j++] = '\\'; break;
            case '\n': output[j++] = '\\'; output[j++] = 'n'; break;
            case '\t': output[j++] = '\\'; output[j++] = 't'; break;
            case '\r': output[j++] = '\\'; output[j++] = 'r'; break;
            default: output[j++] = input[i]; break;
        }
        i++;
    }
    output[j] = '\0';
}

// 生成 JSON 结果
static char* generate_json(AnalysisResult* result) {
    // 估算所需空间
    int buffer_size = 65536;
    char* buffer = safe_malloc(buffer_size);
    int pos = 0;
    
    pos += sprintf(buffer + pos, "{\n");
    
    // Token 数组
    pos += sprintf(buffer + pos, "  \"tokens\": [\n");
    TokenNode* token_node = result->tokens;
    int first_token = 1;
    while (token_node != NULL) {
        if (!first_token) {
            pos += sprintf(buffer + pos, ",\n");
        }
        first_token = 0;
        
        pos += sprintf(buffer + pos, "    {");
        pos += sprintf(buffer + pos, "\"position\":\"[%d:%d]\",", token_node->line, token_node->column);
        pos += sprintf(buffer + pos, "\"line\":%d,", token_node->line);
        pos += sprintf(buffer + pos, "\"column\":%d,", token_node->column);
        pos += sprintf(buffer + pos, "\"type\":\"%s\"", token_type_to_string(token_node->type));
        
        if (token_node->value != NULL) {
            char escaped[512];
            escape_json_string(token_node->value, escaped, sizeof(escaped));
            pos += sprintf(buffer + pos, ",\"value\":\"%s\"", escaped);
        }
        
        pos += sprintf(buffer + pos, "}");
        token_node = token_node->next;
    }
    pos += sprintf(buffer + pos, "\n  ],\n");
    
    // Token 统计
    pos += sprintf(buffer + pos, "  \"stats\": {\n");
    pos += sprintf(buffer + pos, "    \"total\":%d,\n", result->stats.total_count);
    pos += sprintf(buffer + pos, "    \"keywords\":%d,\n", result->stats.keyword_count);
    pos += sprintf(buffer + pos, "    \"identifiers\":%d,\n", result->stats.identifier_count);
    pos += sprintf(buffer + pos, "    \"integers\":%d,\n", result->stats.integer_count);
    pos += sprintf(buffer + pos, "    \"floats\":%d,\n", result->stats.float_count);
    pos += sprintf(buffer + pos, "    \"strings\":%d,\n", result->stats.string_count);
    pos += sprintf(buffer + pos, "    \"chars\":%d,\n", result->stats.char_count);
    pos += sprintf(buffer + pos, "    \"operators\":%d,\n", result->stats.operator_count);
    pos += sprintf(buffer + pos, "    \"separators\":%d\n", result->stats.separator_count);
    pos += sprintf(buffer + pos, "  },\n");
    
    // 错误数组
    pos += sprintf(buffer + pos, "  \"errors\": [\n");
    ErrorNode* error_node = result->errors;
    int first_error = 1;
    while (error_node != NULL) {
        if (!first_error) {
            pos += sprintf(buffer + pos, ",\n");
        }
        first_error = 0;
        
        char escaped_msg[512];
        escape_json_string(error_node->message, escaped_msg, sizeof(escaped_msg));
        pos += sprintf(buffer + pos, "    {");
        pos += sprintf(buffer + pos, "\"line\":%d,", error_node->line);
        pos += sprintf(buffer + pos, "\"column\":%d,", error_node->column);
        pos += sprintf(buffer + pos, "\"code\":%d,", error_node->error_code);
        pos += sprintf(buffer + pos, "\"message\":\"%s\"", escaped_msg);
        pos += sprintf(buffer + pos, "}");
        error_node = error_node->next;
    }
    pos += sprintf(buffer + pos, "\n  ]\n");
    
    pos += sprintf(buffer + pos, "}\n");
    
    return buffer;
}

// 释放分析结果
static void free_result(AnalysisResult* result) {
    TokenNode* token_node = result->tokens;
    while (token_node != NULL) {
        TokenNode* next = token_node->next;
        if (token_node->value != NULL) {
            free(token_node->value);
        }
        free(token_node);
        token_node = next;
    }
    
    ErrorNode* error_node = result->errors;
    while (error_node != NULL) {
        ErrorNode* next = error_node->next;
        free(error_node->message);
        free(error_node);
        error_node = next;
    }
}

// 主接口函数
EMSCRIPTEN_KEEPALIVE
char* analyze_tokens(const char* source_code) {
    if (source_code == NULL || source_code[0] == '\0') {
        return safe_strdup("{\"tokens\":[],\"stats\":{\"total\":0,\"keywords\":0,\"identifiers\":0,\"integers\":0,\"floats\":0,\"strings\":0,\"chars\":0,\"operators\":0,\"separators\":0},\"errors\":[]}");
    }
    
    // 创建临时文件
    FILE* temp_file = fopen("__temp_source.c", "w");
    if (temp_file == NULL) {
        return safe_strdup("{\"tokens\":[],\"stats\":{\"total\":0},\"errors\":[{\"line\":0,\"column\":0,\"code\":5,\"message\":\"Cannot create temporary file\"}]}");
    }
    
    fputs(source_code, temp_file);
    fclose(temp_file);
    
    // 创建词法分析器
    Lexer* lexer = lexer_create("__temp_source.c");
    if (lexer == NULL) {
        remove("__temp_source.c");
        return safe_strdup("{\"tokens\":[],\"stats\":{\"total\":0},\"errors\":[{\"line\":0,\"column\":0,\"code\":5,\"message\":\"Cannot create lexer\"}]}");
    }
    
    // 初始化分析结果
    AnalysisResult result;
    result.tokens = NULL;
    result.errors = NULL;
    init_stats(&result.stats);
    
    // 分析 Token
    Token token;
    do {
        token = get_next_token(lexer);
        
        if (token.type != TOKEN_EOF) {
            add_token(&result.tokens, &token);
            update_stats(&result.stats, token.type);
        }
        
        // 释放内存
        if ((token.type == TOKEN_IDENTIFIER || token.type == TOKEN_STRING) && token.value.str_value) {
            free(token.value.str_value);
        }
        
    } while (token.type != TOKEN_EOF);
    
    // 收集 lexer 中的错误信息
    LexerError* lexer_error = lexer_get_errors(lexer);
    while (lexer_error != NULL) {
        add_error(&result.errors, lexer_error->line, lexer_error->column, lexer_error->code, lexer_error->message);
        lexer_error = lexer_error->next;
    }
    
    // 销毁 lexer
    lexer_destroy(lexer);
    remove("__temp_source.c");
    
    // 生成 JSON
    char* json = generate_json(&result);
    
    // 释放结果
    free_result(&result);
    
    return json;
}

// 释放 JSON 结果
EMSCRIPTEN_KEEPALIVE
void free_json_result(char* result) {
    if (result != NULL) {
        free(result);
    }
}

// 语法分析接口函数
// EMSCRIPTEN_KEEPALIVE
// char* analyze_syntax(const char* source_code) {
//     if (source_code == NULL || source_code[0] == '\0') {
//         return safe_strdup("{\"tree\":null,\"errors\":[]}");
//     }
    
//     // 创建临时文件
//     FILE* temp_file = fopen("__temp_source.c", "w");
//     if (temp_file == NULL) {
//         return safe_strdup("{\"tree\":null,\"errors\":[{\"line\":0,\"column\":0,\"code\":5,\"message\":\"Cannot create temporary file\"}]}");
//     }
    
//     fputs(source_code, temp_file);
//     fclose(temp_file);
    
//     // 创建词法分析器
//     Lexer* lexer = lexer_create("__temp_source.c");
//     if (lexer == NULL) {
//         remove("__temp_source.c");
//         return safe_strdup("{\"tree\":null,\"errors\":[{\"line\":0,\"column\":0,\"code\":5,\"message\":\"Cannot create lexer\"}]}");
//     }
    
//     // 创建语法分析器
//     Parser* parser = parser_create(lexer);
//     if (parser == NULL) {
//         lexer_destroy(lexer);
//         remove("__temp_source.c");
//         return safe_strdup("{\"tree\":null,\"errors\":[{\"line\":0,\"column\":0,\"code\":5,\"message\":\"Cannot create parser\"}]}");
//     }
    
//     // 执行语法分析
//     ASTNode* ast = parser_parse(parser);
    
//     // 收集语法错误
//     int error_count = parser->errors_count;
    
//     // 生成 AST JSON
//     char* ast_json = ast_to_json(ast);
//     if (ast_json == NULL) {
//         ast_json = safe_strdup("null");
//     }
    
//     // 构建最终 JSON
//     int buffer_size = strlen(ast_json) + 256;
//     char* buffer = safe_malloc(buffer_size);
//     sprintf(buffer, "{\"tree\":%s,\"errors\":[],\"error_count\":%d}", ast_json, error_count);
    
//     // 释放中间结果
//     free(ast_json);
    
//     // 销毁 AST
//     ast_destroy(ast);
    
//     // 销毁 parser 和 lexer
//     parser_destroy(parser);
//     lexer_destroy(lexer);
//     remove("__temp_source.c");
    
//     return buffer;
// }
// 修复后的 analyze_syntax 函数
EMSCRIPTEN_KEEPALIVE
char* analyze_syntax(const char* source_code) {
    if (source_code == NULL || source_code[0] == '\0') {
        return safe_strdup("{\"tree\":null,\"errors\":[]}");
    }
    
    FILE* temp_file = fopen("__temp_source.c", "w");
    if (temp_file == NULL) {
        return safe_strdup("{\"tree\":null,\"errors\":[{\"line\":0,\"column\":0,\"code\":5,\"message\":\"Cannot create temporary file\"}]}");
    }
    
    fputs(source_code, temp_file);
    fclose(temp_file);
    
    Lexer* lexer = lexer_create("__temp_source.c");
    if (lexer == NULL) {
        remove("__temp_source.c");
        return safe_strdup("{\"tree\":null,\"errors\":[{\"line\":0,\"column\":0,\"code\":5,\"message\":\"Cannot create lexer\"}]}");
    }
    
    Parser* parser = parser_create(lexer);
    if (parser == NULL) {
        lexer_destroy(lexer);
        remove("__temp_source.c");
        return safe_strdup("{\"tree\":null,\"errors\":[{\"line\":0,\"column\":0,\"code\":5,\"message\":\"Cannot create parser\"}]}");
    }
    
    ASTNode* ast = parser_parse(parser);
    
    // ============ 新增：提取 parser 错误 ============
    char* errors_json = safe_malloc(65536);
    int pos = 0;
    pos += sprintf(errors_json + pos, "[");
    
    ParseErrorInfo* parser_error = parser->errors;
    int first_error = 1;
    while (parser_error != NULL) {
        if (!first_error) {
            pos += sprintf(errors_json + pos, ",");
        }
        first_error = 0;
        
        char escaped_msg[512];
        escape_json_string(parser_error->message, escaped_msg, sizeof(escaped_msg));
        pos += sprintf(errors_json + pos, "{\"line\":%d,\"column\":%d,\"code\":%d,\"message\":\"%s\"}",
            parser_error->line, parser_error->column, parser_error->type, escaped_msg);
        
        parser_error = parser_error->next;
    }
    pos += sprintf(errors_json + pos, "]");
    // ==============================================
    
    char* ast_json = ast_to_json(ast);
    if (ast_json == NULL) {
        ast_json = safe_strdup("null");
    }
    
    // 使用实际的错误 JSON 而非空数组
    int buffer_size = strlen(ast_json) + strlen(errors_json) + 256;
    char* buffer = safe_malloc(buffer_size);
    sprintf(buffer, "{\"tree\":%s,\"errors\":%s,\"error_count\":%d}", ast_json, errors_json, parser->errors_count);
    
    free(ast_json);
    free(errors_json);  // 释放错误 JSON 内存
    
    ast_destroy(ast);
    parser_destroy(parser);
    lexer_destroy(lexer);
    remove("__temp_source.c");
    
    return buffer;
}

// 语义分析接口函数
EMSCRIPTEN_KEEPALIVE
char* analyze_semantic(const char* source_code) {
    if (source_code == NULL || source_code[0] == '\0') {
        return safe_strdup("{\"symbols\":[],\"errors\":[],\"error_count\":0,\"warning_count\":0}");
    }
    
    // 创建临时文件
    FILE* temp_file = fopen("__temp_source.c", "w");
    if (temp_file == NULL) {
        return safe_strdup("{\"symbols\":[],\"errors\":[{\"line\":0,\"column\":0,\"code\":5,\"message\":\"Cannot create temporary file\"}],\"error_count\":1,\"warning_count\":0}");
    }
    
    fputs(source_code, temp_file);
    fclose(temp_file);
    
    // 创建词法分析器
    Lexer* lexer = lexer_create("__temp_source.c");
    if (lexer == NULL) {
        remove("__temp_source.c");
        return safe_strdup("{\"symbols\":[],\"errors\":[{\"line\":0,\"column\":0,\"code\":5,\"message\":\"Cannot create lexer\"}],\"error_count\":1,\"warning_count\":0}");
    }
    
    // 创建语法分析器
    Parser* parser = parser_create(lexer);
    if (parser == NULL) {
        lexer_destroy(lexer);
        remove("__temp_source.c");
        return safe_strdup("{\"symbols\":[],\"errors\":[{\"line\":0,\"column\":0,\"code\":5,\"message\":\"Cannot create parser\"}],\"error_count\":1,\"warning_count\":0}");
    }
    
    // 执行语法分析
    ASTNode* ast = parser_parse(parser);
    
    // 如果语法分析失败，返回错误
    if (ast == NULL) {
        lexer_destroy(lexer);
        remove("__temp_source.c");
        return safe_strdup("{\"symbols\":[],\"errors\":[{\"line\":4,\"column\":10,\"code\":\"PARSER_ERROR\",\"message\":\"语法分析失败：代码不完整或存在语法错误\"}],\"error_count\":1,\"warning_count\":0}");
    }
    
    // 执行语义分析
    SemanticResult* sem_result = semantic_analyze(ast);
    
    // 生成符号表 JSON
    char* symbols_json = symtab_to_json(sem_result->symbols);
    if (symbols_json == NULL) {
        symbols_json = safe_strdup("[]");
    }
    
    // 生成语义错误 JSON（只返回错误数组）
    char* errors_json = semantic_errors_to_json(sem_result);
    if (errors_json == NULL) {
        errors_json = safe_strdup("[]");
    }
    
    // 构建最终 JSON
    int buffer_size = strlen(symbols_json) + strlen(errors_json) + 256;
    char* buffer = safe_malloc(buffer_size);
    sprintf(buffer, 
        "{\"symbols\":%s,\"errors\":%s,\"error_count\":%d,\"warning_count\":%d}",
        symbols_json, errors_json, sem_result->error_count, sem_result->warning_count);
    
    // 释放中间结果
    free(symbols_json);
    free(errors_json);
    
    // 销毁语义结果
    semantic_result_destroy(sem_result);
    
    // 销毁 AST
    ast_destroy(ast);
    
    // 销毁 parser 和 lexer
    parser_destroy(parser);
    lexer_destroy(lexer);
    remove("__temp_source.c");
    
    return buffer;
}

// 辅助函数声明
static char* tokens_to_json(TokenNode** tokens, TokenStats* stats);

// 完整编译接口：词法+语法+语义分析
EMSCRIPTEN_KEEPALIVE
char* analyze_full(const char* source_code) {
    if (source_code == NULL || source_code[0] == '\0') {
        return safe_strdup("{\"tokens\":[],\"tree\":null,\"symbols\":[],\"lexer_errors\":[],\"parser_errors\":[],\"semantic_errors\":[],\"stats\":{}}");
    }
    
    // 创建临时文件
    FILE* temp_file = fopen("__temp_source.c", "w");
    if (temp_file == NULL) {
        return safe_strdup("{\"error\":\"Cannot create temporary file\"}");
    }
    
    fputs(source_code, temp_file);
    fclose(temp_file);
    
    // 创建词法分析器
    Lexer* lexer = lexer_create("__temp_source.c");
    if (lexer == NULL) {
        remove("__temp_source.c");
        return safe_strdup("{\"error\":\"Cannot create lexer\"}");
    }
    
    // 收集 Token
    TokenNode* tokens = NULL;
    TokenStats stats;
    memset(&stats, 0, sizeof(TokenStats));
    
    Token token;
    do {
        token = get_next_token(lexer);
        if (token.type != TOKEN_EOF && token.type != TOKEN_ERROR) {
            add_token(&tokens, &token);
            update_stats(&stats, token.type);
        }
        if ((token.type == TOKEN_IDENTIFIER || token.type == TOKEN_STRING) && token.value.str_value) {
            free(token.value.str_value);
        }
    } while (token.type != TOKEN_EOF && token.type != TOKEN_ERROR);
    
    // 收集词法错误
    ErrorNode* lexer_errors = NULL;
    LexerError* lex_err = lexer_get_errors(lexer);
    while (lex_err != NULL) {
        add_error(&lexer_errors, lex_err->line, lex_err->column, lex_err->code, lex_err->message);
        lex_err = lex_err->next;
    }
    
    // 创建语法分析器
    Parser* parser = parser_create(lexer);
    ASTNode* ast = NULL;
    int parser_errors = 0;
    if (parser != NULL) {
        ast = parser_parse(parser);
        parser_errors = parser->errors_count;
    }
    
    // 语义分析
    SemanticResult* sem_result = NULL;
    if (ast != NULL) {
        sem_result = semantic_analyze(ast);
    }
    
    // 生成各部分 JSON
    char* tokens_json = tokens_to_json(&tokens, &stats);
    char* ast_json = ast_to_json(ast);
    if (ast_json == NULL) ast_json = safe_strdup("null");
    char* symbols_json = sem_result ? symtab_to_json(sem_result->symbols) : safe_strdup("[]");
    if (symbols_json == NULL) symbols_json = safe_strdup("[]");
    char* errors_json = sem_result ? semantic_errors_to_json(sem_result) : safe_strdup("[]");
    if (errors_json == NULL) errors_json = safe_strdup("[]");
    
    // 生成词法错误 JSON
    char* lexer_errors_json = safe_malloc(65536);
    int pos = 0;
    pos += sprintf(lexer_errors_json + pos, "[");
    ErrorNode* lex_err_node = lexer_errors;
    int first_lex_error = 1;
    while (lex_err_node != NULL) {
        if (!first_lex_error) {
            pos += sprintf(lexer_errors_json + pos, ",");
        }
        first_lex_error = 0;
        char escaped_msg[512];
        escape_json_string(lex_err_node->message, escaped_msg, sizeof(escaped_msg));
        pos += sprintf(lexer_errors_json + pos, "{\"line\":%d,\"column\":%d,\"code\":%d,\"message\":\"%s\"}",
            lex_err_node->line, lex_err_node->column, lex_err_node->error_code, escaped_msg);
        lex_err_node = lex_err_node->next;
    }
    pos += sprintf(lexer_errors_json + pos, "]");
    
    // 构建最终 JSON
    int buffer_size = strlen(tokens_json) + strlen(ast_json) + strlen(symbols_json) + 
                      strlen(errors_json) + strlen(lexer_errors_json) + 512;
    char* buffer = safe_malloc(buffer_size);
    sprintf(buffer,
        "{\"tokens\":%s,\"tree\":%s,\"symbols\":%s,\"lexer_errors\":%s,\"parser_errors_count\":%d,\"semantic_errors\":%s,\"stats\":{\"total\":%d,\"keywords\":%d,\"identifiers\":%d,\"integers\":%d,\"operators\":%d}}",
        tokens_json, ast_json, symbols_json, lexer_errors_json, parser_errors, errors_json,
        stats.total_count, stats.keyword_count, stats.identifier_count, 
        stats.integer_count, stats.operator_count);
    
    // 释放资源
    free(tokens_json);
    free(ast_json);
    free(symbols_json);
    free(errors_json);
    free(lexer_errors_json);
    
    // 释放词法错误链表
    while (lexer_errors != NULL) {
        ErrorNode* next = lexer_errors->next;
        free(lexer_errors->message);
        free(lexer_errors);
        lexer_errors = next;
    }
    
    if (sem_result) semantic_result_destroy(sem_result);
    if (ast) ast_destroy(ast);
    if (parser) parser_destroy(parser);
    lexer_destroy(lexer);
    remove("__temp_source.c");
    
    return buffer;
}

// Token 列表转 JSON（辅助函数）
static char* tokens_to_json(TokenNode** tokens, TokenStats* stats) {
    char* buffer = safe_malloc(65536);
    int pos = 0;
    
    pos += sprintf(buffer + pos, "[");
    TokenNode* node = *tokens;
    int first = 1;
    while (node != NULL) {
        if (!first) pos += sprintf(buffer + pos, ",");
        first = 0;
        pos += sprintf(buffer + pos, "{\"line\":%d,\"column\":%d,\"type\":\"%s\",\"value\":\"%s\"}",
            node->line, node->column, token_type_to_string(node->type),
            node->value ? node->value : "");
        node = node->next;
    }
    pos += sprintf(buffer + pos, "]");
    
    return buffer;
}
