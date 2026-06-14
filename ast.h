#ifndef AST_H
#define AST_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "token.h"

typedef enum {
    NODE_PROGRAM,
    NODE_STATEMENT_LIST,
    NODE_DECL_STMT,
    NODE_ASSIGN_STMT,
    NODE_IF_STMT,
    NODE_WHILE_STMT,
    NODE_READ_STMT,
    NODE_WRITE_STMT,
    NODE_BREAK_STMT,
    NODE_CONTINUE_STMT,
    NODE_RETURN_STMT,

    NODE_FOR_STMT,
    
    NODE_EXPR_BINARY,
    NODE_EXPR_UNARY,
    NODE_EXPR_LITERAL,
    NODE_EXPR_IDENTIFIER,
    NODE_EXPR_ASSIGN,
    NODE_EXPR_CALL,
    NODE_EXPR_ARRAY_ACCESS,
    NODE_EXPR_STRUCT_ACCESS
} NodeType;

typedef struct ASTNode ASTNode;

struct ASTNode {
    NodeType type;
    union {
        struct {
            ASTNode* statements;
        } program;
        
        struct {
            ASTNode* head;
            ASTNode* tail;
        } stmt_list;

        struct {
            TokenType var_type;
            char* identifier;
            ASTNode* initializer;
        } decl_stmt;
        
        struct {
            char* identifier;
            ASTNode* expression;
        } assign_stmt;
        
        struct {
            ASTNode* condition;
            ASTNode* then_branch;
            ASTNode* else_branch;
        } if_stmt;
        
        struct {
            ASTNode* condition;
            ASTNode* body;
        } while_stmt;
        
        struct {
            char* identifier;
        } read_stmt;
        
        struct {
            ASTNode* expression;
        } write_stmt;
        
        struct {
            ASTNode* expression;
        } return_stmt;
        
        struct {
            ASTNode* init;
            ASTNode* condition;
            ASTNode* update;
            ASTNode* body;
        } for_stmt;
        
        struct {
            int op;
            ASTNode* left;
            ASTNode* right;
        } binary_expr;
        
        struct {
            int op;
            ASTNode* operand;
        } unary_expr;
        
        struct {
            TokenType literal_type;
            union {
                int int_val;
                double float_val;
                char* str_val;
                char char_val;
            } value;
        } literal_expr;
        
        struct {
            char* name;
        } identifier_expr;
        
        struct {
            ASTNode* arguments;
        } call_expr;
        
        struct {
            ASTNode* array;
            ASTNode* index;
        } array_access_expr;
        
        struct {
            ASTNode* struct_expr;
            char* field_name;
        } struct_access_expr;
    } data;
    
    int line;
    int column;
    ASTNode* next;
};

ASTNode* ast_create_program(ASTNode* statements, int line, int column);
ASTNode* ast_create_stmt_list(ASTNode* head, ASTNode* tail, int line, int column);
ASTNode* ast_create_decl_stmt(TokenType var_type, const char* identifier, ASTNode* initializer, int line, int column);
ASTNode* ast_create_assign_stmt(const char* identifier, ASTNode* expression, int line, int column);
ASTNode* ast_create_if_stmt(ASTNode* condition, ASTNode* then_branch, ASTNode* else_branch, int line, int column);
ASTNode* ast_create_while_stmt(ASTNode* condition, ASTNode* body, int line, int column);
ASTNode* ast_create_read_stmt(const char* identifier, int line, int column);
ASTNode* ast_create_write_stmt(ASTNode* expression, int line, int column);
ASTNode* ast_create_break_stmt(int line, int column);
ASTNode* ast_create_continue_stmt(int line, int column);
ASTNode* ast_create_return_stmt(ASTNode* expression, int line, int column);
ASTNode* ast_create_for_stmt(ASTNode* init, ASTNode* condition, ASTNode* update, ASTNode* body, int line, int column);

ASTNode* ast_create_binary_expr(int op, ASTNode* left, ASTNode* right, int line, int column);
ASTNode* ast_create_unary_expr(int op, ASTNode* operand, int line, int column);
ASTNode* ast_create_literal_expr(TokenType literal_type, int line, int column, ...);
ASTNode* ast_create_identifier_expr(const char* name, int line, int column);
ASTNode* ast_create_call_expr(const char* func_name, ASTNode* arguments, int line, int column);
ASTNode* ast_create_array_access(ASTNode* array, ASTNode* index, int line, int column);
ASTNode* ast_create_struct_access(ASTNode* struct_expr, const char* field_name, int line, int column);

void ast_destroy(ASTNode* node);
void ast_print(ASTNode* node, int indent);

char* ast_to_json(ASTNode* node);

#endif
