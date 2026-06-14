#include "ast.h"
#include "common.h"
#include <stdarg.h>
#include <stddef.h>

#define JSON_BUFFER_INITIAL_SIZE 4096

static ASTNode* ast_create_node(NodeType type, int line, int column) {
    ASTNode* node = (ASTNode*)safe_malloc(sizeof(ASTNode));
    node->type = type;
    node->line = line;     
    node->column = column; 
    node->next = NULL;
    return node;
}

ASTNode* ast_create_program(ASTNode* statements, int line, int column) {
    ASTNode* node = ast_create_node(NODE_PROGRAM, line, column);
    node->data.program.statements = statements;
    return node;
}

ASTNode* ast_create_stmt_list(ASTNode* head, ASTNode* tail, int line, int column) {
    ASTNode* node = ast_create_node(NODE_STATEMENT_LIST, line, column);
    node->data.stmt_list.head = head;
    node->data.stmt_list.tail = tail;
    return node;
}

ASTNode* ast_create_decl_stmt(TokenType var_type, const char* identifier, ASTNode* initializer, int line, int column) {
    ASTNode* node = ast_create_node(NODE_DECL_STMT, line, column);
    node->data.decl_stmt.var_type = var_type;
    node->data.decl_stmt.identifier = safe_strdup(identifier);
    node->data.decl_stmt.initializer = initializer;
    return node;
}

ASTNode* ast_create_assign_stmt(const char* identifier, ASTNode* expression, int line, int column) {
    ASTNode* node = ast_create_node(NODE_ASSIGN_STMT, line, column);
    node->data.assign_stmt.identifier = safe_strdup(identifier);
    node->data.assign_stmt.expression = expression;
    return node;
}

ASTNode* ast_create_if_stmt(ASTNode* condition, ASTNode* then_branch, ASTNode* else_branch, int line, int column) {
    ASTNode* node = ast_create_node(NODE_IF_STMT, line, column);
    node->data.if_stmt.condition = condition;
    node->data.if_stmt.then_branch = then_branch;
    node->data.if_stmt.else_branch = else_branch;
    return node;
}

ASTNode* ast_create_while_stmt(ASTNode* condition, ASTNode* body, int line, int column) {
    ASTNode* node = ast_create_node(NODE_WHILE_STMT, line, column);
    node->data.while_stmt.condition = condition;
    node->data.while_stmt.body = body;
    return node;
}

ASTNode* ast_create_read_stmt(const char* identifier, int line, int column) {
    ASTNode* node = ast_create_node(NODE_READ_STMT, line, column);
    node->data.read_stmt.identifier = safe_strdup(identifier);
    return node;
}

ASTNode* ast_create_write_stmt(ASTNode* expression, int line, int column) {
    ASTNode* node = ast_create_node(NODE_WRITE_STMT, line, column);
    node->data.write_stmt.expression = expression;
    return node;
}

ASTNode* ast_create_break_stmt(int line, int column) {
    return ast_create_node(NODE_BREAK_STMT, line, column);
}

ASTNode* ast_create_continue_stmt(int line, int column) {
    return ast_create_node(NODE_CONTINUE_STMT, line, column);
}

ASTNode* ast_create_return_stmt(ASTNode* expression, int line, int column) {
    ASTNode* node = ast_create_node(NODE_RETURN_STMT, line, column);
    node->data.return_stmt.expression = expression;
    return node;
}

ASTNode* ast_create_for_stmt(ASTNode* init, ASTNode* condition, ASTNode* update, ASTNode* body, int line, int column) {
    ASTNode* node = ast_create_node(NODE_FOR_STMT, line, column);
    node->data.for_stmt.init = init;
    node->data.for_stmt.condition = condition;
    node->data.for_stmt.update = update;
    node->data.for_stmt.body = body;
    return node;
}

ASTNode* ast_create_binary_expr(int op, ASTNode* left, ASTNode* right, int line, int column) {
    ASTNode* node = ast_create_node(NODE_EXPR_BINARY, line, column);
    node->data.binary_expr.op = op;
    node->data.binary_expr.left = left;
    node->data.binary_expr.right = right;
    return node;
}

ASTNode* ast_create_unary_expr(int op, ASTNode* operand, int line, int column) {
    ASTNode* node = ast_create_node(NODE_EXPR_UNARY, line, column);
    node->data.unary_expr.op = op;
    node->data.unary_expr.operand = operand;
    return node;
}

ASTNode* ast_create_literal_expr(TokenType literal_type, int line, int column, ...) {
    ASTNode* node = ast_create_node(NODE_EXPR_LITERAL, line, column);
    node->data.literal_expr.literal_type = literal_type;
    
    va_list args;
    va_start(args, column);
    
    switch (literal_type) {
        case TOKEN_INTEGER:
            node->data.literal_expr.value.int_val = va_arg(args, int);
            break;
        case TOKEN_FLOAT:
            node->data.literal_expr.value.float_val = va_arg(args, double);
            break;
        case TOKEN_STRING: {
            const char* str = va_arg(args, const char*);
            node->data.literal_expr.value.str_val = safe_strdup(str);
            break;
        }
        case TOKEN_CHAR:
            node->data.literal_expr.value.char_val = (char)va_arg(args, int);
            break;
        default:
            break;
    }
    
    va_end(args);
    return node;
}

ASTNode* ast_create_identifier_expr(const char* name, int line, int column) {
    ASTNode* node = ast_create_node(NODE_EXPR_IDENTIFIER, line, column);
    node->data.identifier_expr.name = safe_strdup(name);
    return node;
}

ASTNode* ast_create_call_expr(const char* func_name, ASTNode* arguments, int line, int column) {
    ASTNode* node = ast_create_node(NODE_EXPR_CALL, line, column);
    node->data.call_expr.arguments = arguments;
    (void)func_name;
    return node;
}

ASTNode* ast_create_array_access(ASTNode* array, ASTNode* index, int line, int column) {
    ASTNode* node = ast_create_node(NODE_EXPR_ARRAY_ACCESS, line, column);
    node->data.array_access_expr.array = array;
    node->data.array_access_expr.index = index;
    return node;
}

ASTNode* ast_create_struct_access(ASTNode* struct_expr, const char* field_name, int line, int column) {
    ASTNode* node = ast_create_node(NODE_EXPR_STRUCT_ACCESS, line, column);
    node->data.struct_access_expr.struct_expr = struct_expr;
    node->data.struct_access_expr.field_name = safe_strdup(field_name);
    return node;
}

void ast_destroy(ASTNode* node) {
    if (!node) return;
    
    switch (node->type) {
        case NODE_PROGRAM:
            ast_destroy(node->data.program.statements);
            break;
        case NODE_STATEMENT_LIST:
            ast_destroy(node->data.stmt_list.head);
            ast_destroy(node->data.stmt_list.tail);
            break;
        case NODE_DECL_STMT:
            free(node->data.decl_stmt.identifier);
            ast_destroy(node->data.decl_stmt.initializer);
            break;
        case NODE_ASSIGN_STMT:
            free(node->data.assign_stmt.identifier);
            ast_destroy(node->data.assign_stmt.expression);
            break;
        case NODE_IF_STMT:
            ast_destroy(node->data.if_stmt.condition);
            ast_destroy(node->data.if_stmt.then_branch);
            ast_destroy(node->data.if_stmt.else_branch);
            break;
        case NODE_WHILE_STMT:
            ast_destroy(node->data.while_stmt.condition);
            ast_destroy(node->data.while_stmt.body);
            break;
        case NODE_READ_STMT:
            free(node->data.read_stmt.identifier);
            break;
        case NODE_WRITE_STMT:
            ast_destroy(node->data.write_stmt.expression);
            break;
        case NODE_RETURN_STMT:
            ast_destroy(node->data.return_stmt.expression);
            break;
        case NODE_FOR_STMT:
            ast_destroy(node->data.for_stmt.init);
            ast_destroy(node->data.for_stmt.condition);
            ast_destroy(node->data.for_stmt.update);
            ast_destroy(node->data.for_stmt.body);
            break;
        case NODE_EXPR_BINARY:
            ast_destroy(node->data.binary_expr.left);
            ast_destroy(node->data.binary_expr.right);
            break;
        case NODE_EXPR_UNARY:
            ast_destroy(node->data.unary_expr.operand);
            break;
        case NODE_EXPR_LITERAL:
            if (node->data.literal_expr.literal_type == TOKEN_STRING) {
                free(node->data.literal_expr.value.str_val);
            }
            break;
        case NODE_EXPR_IDENTIFIER:
            free(node->data.identifier_expr.name);
            break;
        case NODE_EXPR_CALL:
            ast_destroy(node->data.call_expr.arguments);
            break;
        case NODE_EXPR_ARRAY_ACCESS:
            ast_destroy(node->data.array_access_expr.array);
            ast_destroy(node->data.array_access_expr.index);
            break;
        case NODE_EXPR_STRUCT_ACCESS:
            ast_destroy(node->data.struct_access_expr.struct_expr);
            free(node->data.struct_access_expr.field_name);
            break;
        default:
            break;
    }
    
    ast_destroy(node->next);
    free(node);
}

static const char* node_type_to_string(NodeType type) {
    switch (type) {
        case NODE_PROGRAM: return "Program";
        case NODE_STATEMENT_LIST: return "StatementList";
        case NODE_DECL_STMT: return "DeclStmt";
        case NODE_ASSIGN_STMT: return "AssignStmt";
        case NODE_IF_STMT: return "IfStmt";
        case NODE_WHILE_STMT: return "WhileStmt";
        case NODE_READ_STMT: return "ReadStmt";
        case NODE_WRITE_STMT: return "WriteStmt";
        case NODE_BREAK_STMT: return "BreakStmt";
        case NODE_CONTINUE_STMT: return "ContinueStmt";
        case NODE_RETURN_STMT: return "ReturnStmt";
        case NODE_FOR_STMT: return "ForStmt";
        case NODE_EXPR_BINARY: return "BinaryExpr";
        case NODE_EXPR_UNARY: return "UnaryExpr";
        case NODE_EXPR_LITERAL: return "LiteralExpr";
        case NODE_EXPR_IDENTIFIER: return "IdentifierExpr";
        case NODE_EXPR_CALL: return "CallExpr";
        case NODE_EXPR_ARRAY_ACCESS: return "ArrayAccess";
        case NODE_EXPR_STRUCT_ACCESS: return "StructAccess";
        default: return "Unknown";
    }
}

static const char* op_to_string(int op) {
    switch (op) {
        case TOKEN_OPERATOR_PLUS: return "+";
        case TOKEN_OPERATOR_MINUS: return "-";
        case TOKEN_OPERATOR_MULTIPLY: return "*";
        case TOKEN_OPERATOR_DIVIDE: return "/";
        case TOKEN_OPERATOR_MOD: return "%";
        case TOKEN_COMPARISON_EQUAL: return "==";
        case TOKEN_COMPARISON_NOT_EQUAL: return "!=";
        case TOKEN_COMPARISON_LESS: return "<";
        case TOKEN_COMPARISON_GREATER: return ">";
        case TOKEN_COMPARISON_LESS_EQUAL: return "<=";
        case TOKEN_COMPARISON_GREATER_EQUAL: return ">=";
        case TOKEN_LOGICAL_AND: return "&&";
        case TOKEN_LOGICAL_OR: return "||";
        case TOKEN_LOGICAL_NOT: return "!";
        case TOKEN_OPERATOR_ASSIGN: return "=";
        default: return "unknown";
    }
}

void ast_print(ASTNode* node, int indent) {
    if (!node) return;
    
    for (int i = 0; i < indent; i++) {
        printf("  ");
    }
    
    printf("%s", node_type_to_string(node->type));
    
    switch (node->type) {
        case NODE_DECL_STMT:
            printf(" (%s %s)", token_type_to_string(node->data.decl_stmt.var_type), node->data.decl_stmt.identifier);
            break;
        case NODE_ASSIGN_STMT:
            printf(" (%s)", node->data.assign_stmt.identifier);
            break;
        case NODE_READ_STMT:
            printf(" (%s)", node->data.read_stmt.identifier);
            break;
        case NODE_EXPR_LITERAL:
            printf(" (");
            switch (node->data.literal_expr.literal_type) {
                case TOKEN_INTEGER: printf("%d", node->data.literal_expr.value.int_val); break;
                case TOKEN_FLOAT: printf("%.6f", node->data.literal_expr.value.float_val); break;
                case TOKEN_STRING: printf("\"%s\"", node->data.literal_expr.value.str_val); break;
                case TOKEN_CHAR: printf("'%c'", node->data.literal_expr.value.char_val); break;
                default: break;
            }
            printf(")");
            break;
        case NODE_EXPR_IDENTIFIER:
            printf(" (%s)", node->data.identifier_expr.name);
            break;
        case NODE_EXPR_BINARY:
        case NODE_EXPR_UNARY:
            printf(" (%s)", op_to_string(node->type == NODE_EXPR_BINARY ? 
                                        node->data.binary_expr.op : node->data.unary_expr.op));
            break;
        default:
            break;
    }
    
    printf("\n");
    
    switch (node->type) {
        case NODE_PROGRAM:
            ast_print(node->data.program.statements, indent + 1);
            break;
        case NODE_STATEMENT_LIST:
            ast_print(node->data.stmt_list.head, indent + 1);
            ast_print(node->data.stmt_list.tail, indent);
            break;
        case NODE_DECL_STMT:
            ast_print(node->data.decl_stmt.initializer, indent + 1);
            break;
        case NODE_ASSIGN_STMT:
            ast_print(node->data.assign_stmt.expression, indent + 1);
            break;
        case NODE_IF_STMT:
            ast_print(node->data.if_stmt.condition, indent + 1);
            ast_print(node->data.if_stmt.then_branch, indent + 1);
            ast_print(node->data.if_stmt.else_branch, indent + 1);
            break;
        case NODE_WHILE_STMT:
            ast_print(node->data.while_stmt.condition, indent + 1);
            ast_print(node->data.while_stmt.body, indent + 1);
            break;
        case NODE_FOR_STMT:
            ast_print(node->data.for_stmt.init, indent + 1);
            ast_print(node->data.for_stmt.condition, indent + 1);
            ast_print(node->data.for_stmt.update, indent + 1);
            ast_print(node->data.for_stmt.body, indent + 1);
            break;
        case NODE_WRITE_STMT:
            ast_print(node->data.write_stmt.expression, indent + 1);
            break;
        case NODE_RETURN_STMT:
            ast_print(node->data.return_stmt.expression, indent + 1);
            break;
        case NODE_EXPR_BINARY:
            ast_print(node->data.binary_expr.left, indent + 1);
            ast_print(node->data.binary_expr.right, indent + 1);
            break;
        case NODE_EXPR_UNARY:
            ast_print(node->data.unary_expr.operand, indent + 1);
            break;
        default:
            break;
    }
    
    if (node->next) {
        ast_print(node->next, indent);
    }
}

typedef struct {
    char* buffer;
    size_t size;
    size_t capacity;
} JsonBuffer;

static JsonBuffer* json_buffer_create(void) {
    JsonBuffer* jb = (JsonBuffer*)safe_malloc(sizeof(JsonBuffer));
    jb->capacity = JSON_BUFFER_INITIAL_SIZE;
    jb->size = 0;
    jb->buffer = (char*)safe_malloc(jb->capacity);
    return jb;
}

static void json_buffer_append(JsonBuffer* jb, const char* str) {
    size_t len = strlen(str);
    while (jb->size + len >= jb->capacity) {
        jb->capacity *= 2;
        jb->buffer = (char*)safe_realloc(jb->buffer, jb->capacity);
    }
    memcpy(jb->buffer + jb->size, str, len);
    jb->size += len;
}

static void json_buffer_append_fmt(JsonBuffer* jb, const char* fmt, ...) {
    char temp[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(temp, sizeof(temp), fmt, args);
    va_end(args);
    json_buffer_append(jb, temp);
}

static void json_buffer_destroy(JsonBuffer* jb) {
    free(jb->buffer);
    free(jb);
}

static void ast_to_json_recursive(ASTNode* node, JsonBuffer* jb) {
    if (!node) {
        json_buffer_append(jb, "null");
        return;
    }
    
    json_buffer_append(jb, "{");
    json_buffer_append_fmt(jb, "\"type\":\"%s\",", node_type_to_string(node->type));
    json_buffer_append_fmt(jb, "\"line\":%d,", node->line);
    json_buffer_append_fmt(jb, "\"column\":%d", node->column);
    
    switch (node->type) {
        case NODE_PROGRAM:
            json_buffer_append(jb, ",\"statements\":");
            ast_to_json_recursive(node->data.program.statements, jb);
            break;
        case NODE_STATEMENT_LIST:
            json_buffer_append(jb, ",\"head\":");
            ast_to_json_recursive(node->data.stmt_list.head, jb);
            json_buffer_append(jb, ",\"tail\":");
            ast_to_json_recursive(node->data.stmt_list.tail, jb);
            break;
        case NODE_DECL_STMT:
            json_buffer_append_fmt(jb, ",\"var_type\":\"%s\",", token_type_to_string(node->data.decl_stmt.var_type));
            json_buffer_append_fmt(jb, "\"identifier\":\"%s\",", node->data.decl_stmt.identifier);
            json_buffer_append(jb, "\"initializer\":");
            ast_to_json_recursive(node->data.decl_stmt.initializer, jb);
            break;
        case NODE_ASSIGN_STMT:
            json_buffer_append_fmt(jb, ",\"identifier\":\"%s\",", node->data.assign_stmt.identifier);
            json_buffer_append(jb, "\"expression\":");
            ast_to_json_recursive(node->data.assign_stmt.expression, jb);
            break;
        case NODE_IF_STMT:
            json_buffer_append(jb, ",\"condition\":");
            ast_to_json_recursive(node->data.if_stmt.condition, jb);
            json_buffer_append(jb, ",\"then_branch\":");
            ast_to_json_recursive(node->data.if_stmt.then_branch, jb);
            json_buffer_append(jb, ",\"else_branch\":");
            ast_to_json_recursive(node->data.if_stmt.else_branch, jb);
            break;
        case NODE_WHILE_STMT:
            json_buffer_append(jb, ",\"condition\":");
            ast_to_json_recursive(node->data.while_stmt.condition, jb);
            json_buffer_append(jb, ",\"body\":");
            ast_to_json_recursive(node->data.while_stmt.body, jb);
            break;
        case NODE_FOR_STMT:
            json_buffer_append(jb, ",\"init\":");
            ast_to_json_recursive(node->data.for_stmt.init, jb);
            json_buffer_append(jb, ",\"condition\":");
            ast_to_json_recursive(node->data.for_stmt.condition, jb);
            json_buffer_append(jb, ",\"update\":");
            ast_to_json_recursive(node->data.for_stmt.update, jb);
            json_buffer_append(jb, ",\"body\":");
            ast_to_json_recursive(node->data.for_stmt.body, jb);
            break;
        case NODE_READ_STMT:
            json_buffer_append_fmt(jb, ",\"identifier\":\"%s\"", node->data.read_stmt.identifier);
            break;
        case NODE_WRITE_STMT:
            json_buffer_append(jb, ",\"expression\":");
            ast_to_json_recursive(node->data.write_stmt.expression, jb);
            break;
        case NODE_RETURN_STMT:
            json_buffer_append(jb, ",\"expression\":");
            ast_to_json_recursive(node->data.return_stmt.expression, jb);
            break;
        case NODE_EXPR_BINARY:
            json_buffer_append_fmt(jb, ",\"op\":\"%s\",", op_to_string(node->data.binary_expr.op));
            json_buffer_append(jb, "\"left\":");
            ast_to_json_recursive(node->data.binary_expr.left, jb);
            json_buffer_append(jb, ",\"right\":");
            ast_to_json_recursive(node->data.binary_expr.right, jb);
            break;
        case NODE_EXPR_UNARY:
            json_buffer_append_fmt(jb, ",\"op\":\"%s\",", op_to_string(node->data.unary_expr.op));
            json_buffer_append(jb, "\"operand\":");
            ast_to_json_recursive(node->data.unary_expr.operand, jb);
            break;
        case NODE_EXPR_LITERAL:
            json_buffer_append_fmt(jb, ",\"literal_type\":\"%s\",", token_type_to_string(node->data.literal_expr.literal_type));
            json_buffer_append(jb, "\"value\":");
            switch (node->data.literal_expr.literal_type) {
                case TOKEN_INTEGER:
                    json_buffer_append_fmt(jb, "%d", node->data.literal_expr.value.int_val);
                    break;
                case TOKEN_FLOAT:
                    json_buffer_append_fmt(jb, "%.6f", node->data.literal_expr.value.float_val);
                    break;
                case TOKEN_STRING:
                    json_buffer_append_fmt(jb, "\"%s\"", node->data.literal_expr.value.str_val);
                    break;
                case TOKEN_CHAR:
                    json_buffer_append_fmt(jb, "\"%c\"", node->data.literal_expr.value.char_val);
                    break;
                default:
                    json_buffer_append(jb, "null");
                    break;
            }
            break;
        case NODE_EXPR_IDENTIFIER:
            json_buffer_append_fmt(jb, ",\"name\":\"%s\"", node->data.identifier_expr.name);
            break;
        case NODE_EXPR_ARRAY_ACCESS:
            json_buffer_append(jb, ",\"array\":");
            ast_to_json_recursive(node->data.array_access_expr.array, jb);
            json_buffer_append(jb, ",\"index\":");
            ast_to_json_recursive(node->data.array_access_expr.index, jb);
            break;
        case NODE_EXPR_STRUCT_ACCESS:
            json_buffer_append(jb, ",\"struct\":");
            ast_to_json_recursive(node->data.struct_access_expr.struct_expr, jb);
            json_buffer_append_fmt(jb, ",\"field\":\"%s\"", node->data.struct_access_expr.field_name);
            break;
        default:
            break;
    }
    
    if (node->next) {
        json_buffer_append(jb, ",\"next\":");
        ast_to_json_recursive(node->next, jb);
    }
    
    json_buffer_append(jb, "}");
}

char* ast_to_json(ASTNode* node) {
    if (!node) return NULL;
    
    JsonBuffer* jb = json_buffer_create();
    ast_to_json_recursive(node, jb);
    
    char* result = (char*)safe_malloc(jb->size + 1);
    memcpy(result, jb->buffer, jb->size);
    result[jb->size] = '\0';
    
    json_buffer_destroy(jb);
    return result;
}