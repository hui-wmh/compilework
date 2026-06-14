#include "formatter.h"
#include "common.h"
#include <stdarg.h>
#include <string.h>

/* ============================================================
 * Output buffer
 * ============================================================ */

typedef struct {
    char* data;
    size_t len;
    size_t cap;
} FormatBuffer;

static FormatBuffer* fb_create(void) {
    FormatBuffer* fb = (FormatBuffer*)safe_malloc(sizeof(FormatBuffer));
    fb->cap = 4096;
    fb->len = 0;
    fb->data = (char*)safe_malloc(fb->cap);
    fb->data[0] = '\0';
    return fb;
}

static void fb_reserve(FormatBuffer* fb, size_t extra) {
    while (fb->len + extra + 1 > fb->cap) {
        fb->cap *= 2;
        fb->data = (char*)safe_realloc(fb->data, fb->cap);
    }
}

static void fb_append(FormatBuffer* fb, const char* s) {
    if (!s) return;
    size_t n = strlen(s);
    fb_reserve(fb, n);
    memcpy(fb->data + fb->len, s, n + 1);
    fb->len += n;
}

static void fb_appendf(FormatBuffer* fb, const char* fmt, ...) {
    char temp[1024];
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(temp, sizeof(temp), fmt, args);
    va_end(args);
    if (n < 0) return;
    if ((size_t)n < sizeof(temp)) {
        fb_append(fb, temp);
        return;
    }
    char* buf = (char*)safe_malloc((size_t)n + 1);
    va_start(args, fmt);
    vsnprintf(buf, (size_t)n + 1, fmt, args);
    va_end(args);
    fb_append(fb, buf);
    free(buf);
}

static char* fb_finish(FormatBuffer* fb) {
    char* out = fb->data;
    free(fb);
    return out;
}

/* ============================================================
 * Helper: token type to keyword string
 * ============================================================ */

static const char* token_type_to_keyword(TokenType type) {
    switch (type) {
        case TOKEN_KEYWORD_INT:      return "int";
        case TOKEN_KEYWORD_FLOAT:    return "float";
        case TOKEN_KEYWORD_CHAR:     return "char";
        case TOKEN_KEYWORD_VOID:     return "void";
        case TOKEN_KEYWORD_IF:       return "if";
        case TOKEN_KEYWORD_ELSE:     return "else";
        case TOKEN_KEYWORD_WHILE:    return "while";
        case TOKEN_KEYWORD_FOR:      return "for";
        case TOKEN_KEYWORD_RETURN:   return "return";
        case TOKEN_KEYWORD_BREAK:    return "break";
        case TOKEN_KEYWORD_CONTINUE: return "continue";
        default:                     return "unknown";
    }
}

static const char* op_to_str(int op) {
    switch (op) {
        case TOKEN_OPERATOR_PLUS:    return "+";
        case TOKEN_OPERATOR_MINUS:   return "-";
        case TOKEN_OPERATOR_MULTIPLY: return "*";
        case TOKEN_OPERATOR_DIVIDE:  return "/";
        case TOKEN_OPERATOR_MOD:     return "%";
        case TOKEN_COMPARISON_EQUAL:      return "==";
        case TOKEN_COMPARISON_NOT_EQUAL:  return "!=";
        case TOKEN_COMPARISON_LESS:       return "<";
        case TOKEN_COMPARISON_GREATER:    return ">";
        case TOKEN_COMPARISON_LESS_EQUAL:    return "<=";
        case TOKEN_COMPARISON_GREATER_EQUAL: return ">=";
        case TOKEN_LOGICAL_AND:      return "&&";
        case TOKEN_LOGICAL_OR:       return "||";
        case TOKEN_LOGICAL_NOT:      return "!";
        case TOKEN_OPERATOR_ASSIGN:  return "=";
        default:                     return "?";
    }
}

/* ============================================================
 * Indentation helper
 * ============================================================ */

static void write_indent(FormatBuffer* fb, int indent) {
    for (int i = 0; i < indent; i++) {
        fb_append(fb, "    ");
    }
}

/* ============================================================
 * Forward declarations
 * ============================================================ */

static void format_expr(FormatBuffer* fb, ASTNode* node);
static void format_stmt(FormatBuffer* fb, ASTNode* node, int indent);
static void format_stmt_list(FormatBuffer* fb, ASTNode* node, int indent);

/* ============================================================
 * Expression formatting
 * ============================================================ */

static void format_expr(FormatBuffer* fb, ASTNode* node) {
    if (!node) {
        fb_append(fb, "/* null */");
        return;
    }

    switch (node->type) {
    case NODE_EXPR_LITERAL:
        switch (node->data.literal_expr.literal_type) {
            case TOKEN_INTEGER:
                fb_appendf(fb, "%d", node->data.literal_expr.value.int_val);
                break;
            case TOKEN_FLOAT:
                fb_appendf(fb, "%g", node->data.literal_expr.value.float_val);
                break;
            case TOKEN_STRING:
                fb_appendf(fb, "\"%s\"", node->data.literal_expr.value.str_val);
                break;
            case TOKEN_CHAR:
                fb_appendf(fb, "'%c'", node->data.literal_expr.value.char_val);
                break;
            default:
                fb_append(fb, "0");
                break;
        }
        break;

    case NODE_EXPR_IDENTIFIER:
        fb_append(fb, node->data.identifier_expr.name);
        break;

    case NODE_EXPR_BINARY: {
        int op = node->data.binary_expr.op;
        if (op == TOKEN_OPERATOR_ASSIGN) {
            format_expr(fb, node->data.binary_expr.left);
            fb_append(fb, " = ");
            format_expr(fb, node->data.binary_expr.right);
        } else {
            fb_append(fb, "(");
            format_expr(fb, node->data.binary_expr.left);
            fb_appendf(fb, " %s ", op_to_str(op));
            format_expr(fb, node->data.binary_expr.right);
            fb_append(fb, ")");
        }
        break;
    }

    case NODE_EXPR_UNARY:
        fb_appendf(fb, "(%s", op_to_str(node->data.unary_expr.op));
        format_expr(fb, node->data.unary_expr.operand);
        fb_append(fb, ")");
        break;

    case NODE_EXPR_CALL:
        fb_append(fb, "func(");
        /* arguments not fully supported */
        fb_append(fb, ")");
        break;

    case NODE_EXPR_ARRAY_ACCESS:
        format_expr(fb, node->data.array_access_expr.array);
        fb_append(fb, "[");
        format_expr(fb, node->data.array_access_expr.index);
        fb_append(fb, "]");
        break;

    case NODE_EXPR_STRUCT_ACCESS:
        format_expr(fb, node->data.struct_access_expr.struct_expr);
        fb_appendf(fb, ".%s", node->data.struct_access_expr.field_name);
        break;

    default:
        fb_append(fb, "/* unknown expr */");
        break;
    }
}

/* ============================================================
 * Statement formatting
 * ============================================================ */

static void format_stmt(FormatBuffer* fb, ASTNode* node, int indent) {
    if (!node) return;

    switch (node->type) {

    case NODE_PROGRAM:
        format_stmt_list(fb, node->data.program.statements, indent);
        break;

    case NODE_STATEMENT_LIST:
        format_stmt_list(fb, node, indent);
        break;

    case NODE_DECL_STMT: {
        write_indent(fb, indent);
        fb_appendf(fb, "%s %s", token_type_to_keyword(node->data.decl_stmt.var_type),
                   node->data.decl_stmt.identifier);
        if (node->data.decl_stmt.initializer) {
            fb_append(fb, " = ");
            format_expr(fb, node->data.decl_stmt.initializer);
        }
        fb_append(fb, ";\n");

        /* handle comma-separated declarations linked via next */
        if (node->next && node->next->type == NODE_DECL_STMT &&
            node->next->line == node->line) {
            /* skip, handled by next iteration */
        }
        break;
    }

    case NODE_ASSIGN_STMT:
        write_indent(fb, indent);
        fb_appendf(fb, "%s = ", node->data.assign_stmt.identifier);
        format_expr(fb, node->data.assign_stmt.expression);
        fb_append(fb, ";\n");
        break;

    case NODE_IF_STMT:
        write_indent(fb, indent);
        fb_append(fb, "if (");
        format_expr(fb, node->data.if_stmt.condition);
        fb_append(fb, ") {\n");
        format_stmt_list(fb, node->data.if_stmt.then_branch, indent + 1);
        write_indent(fb, indent);
        fb_append(fb, "}");
        if (node->data.if_stmt.else_branch) {
            fb_append(fb, " else {\n");
            format_stmt_list(fb, node->data.if_stmt.else_branch, indent + 1);
            write_indent(fb, indent);
            fb_append(fb, "}");
        }
        fb_append(fb, "\n");
        break;

    case NODE_WHILE_STMT:
        write_indent(fb, indent);
        fb_append(fb, "while (");
        format_expr(fb, node->data.while_stmt.condition);
        fb_append(fb, ") {\n");
        format_stmt_list(fb, node->data.while_stmt.body, indent + 1);
        write_indent(fb, indent);
        fb_append(fb, "}\n");
        break;

    case NODE_FOR_STMT:
        write_indent(fb, indent);
        fb_append(fb, "for (");
        /* init */
        if (node->data.for_stmt.init) {
            if (node->data.for_stmt.init->type == NODE_DECL_STMT) {
                fb_appendf(fb, "%s %s",
                           token_type_to_keyword(node->data.for_stmt.init->data.decl_stmt.var_type),
                           node->data.for_stmt.init->data.decl_stmt.identifier);
                if (node->data.for_stmt.init->data.decl_stmt.initializer) {
                    fb_append(fb, " = ");
                    format_expr(fb, node->data.for_stmt.init->data.decl_stmt.initializer);
                }
            } else if (node->data.for_stmt.init->type == NODE_ASSIGN_STMT) {
                fb_appendf(fb, "%s = ", node->data.for_stmt.init->data.assign_stmt.identifier);
                format_expr(fb, node->data.for_stmt.init->data.assign_stmt.expression);
            }
        }
        fb_append(fb, "; ");
        /* condition */
        if (node->data.for_stmt.condition) {
            format_expr(fb, node->data.for_stmt.condition);
        }
        fb_append(fb, "; ");
        /* update */
        if (node->data.for_stmt.update) {
            if (node->data.for_stmt.update->type == NODE_ASSIGN_STMT) {
                fb_appendf(fb, "%s = ", node->data.for_stmt.update->data.assign_stmt.identifier);
                format_expr(fb, node->data.for_stmt.update->data.assign_stmt.expression);
            } else {
                format_expr(fb, node->data.for_stmt.update);
            }
        }
        fb_append(fb, ") {\n");
        format_stmt_list(fb, node->data.for_stmt.body, indent + 1);
        write_indent(fb, indent);
        fb_append(fb, "}\n");
        break;

    case NODE_WRITE_STMT:
        write_indent(fb, indent);
        fb_append(fb, "write(");
        format_expr(fb, node->data.write_stmt.expression);
        fb_append(fb, ");\n");
        break;

    case NODE_READ_STMT:
        write_indent(fb, indent);
        fb_appendf(fb, "read(%s);\n", node->data.read_stmt.identifier);
        break;

    case NODE_BREAK_STMT:
        write_indent(fb, indent);
        fb_append(fb, "break;\n");
        break;

    case NODE_CONTINUE_STMT:
        write_indent(fb, indent);
        fb_append(fb, "continue;\n");
        break;

    case NODE_RETURN_STMT:
        write_indent(fb, indent);
        fb_append(fb, "return");
        if (node->data.return_stmt.expression) {
            fb_append(fb, " ");
            format_expr(fb, node->data.return_stmt.expression);
        }
        fb_append(fb, ";\n");
        break;

    default:
        break;
    }
}

/* ============================================================
 * Statement list formatting (follows the linked list structure)
 * ============================================================ */

static void format_stmt_list(FormatBuffer* fb, ASTNode* node, int indent) {
    if (!node) return;

    if (node->type == NODE_STATEMENT_LIST) {
        format_stmt(fb, node->data.stmt_list.head, indent);
        format_stmt_list(fb, node->data.stmt_list.tail, indent);
    } else {
        format_stmt(fb, node, indent);
    }
}

/* ============================================================
 * Public API
 * ============================================================ */

char* format_ast(ASTNode* root) {
    if (!root) return safe_strdup("");

    FormatBuffer* fb = fb_create();
    format_stmt(fb, root, 0);
    return fb_finish(fb);
}

char* format_ast_to_json(ASTNode* root) {
    char* formatted = format_ast(root);

    /* JSON-escape the formatted string */
    FormatBuffer* jb = fb_create();
    fb_append(jb, "{\"formatted\":\"");
    for (const char* s = formatted; *s; ++s) {
        switch (*s) {
            case '"':  fb_append(jb, "\\\""); break;
            case '\\': fb_append(jb, "\\\\"); break;
            case '\n': fb_append(jb, "\\n"); break;
            case '\r': fb_append(jb, "\\r"); break;
            case '\t': fb_append(jb, "\\t"); break;
            default:
                if ((unsigned char)*s < 32) {
                    fb_appendf(jb, "\\u%04x", (unsigned char)*s);
                } else {
                    char c[2] = {*s, '\0'};
                    fb_append(jb, c);
                }
                break;
        }
    }
    fb_append(jb, "\"}");

    free(formatted);
    return fb_finish(jb);
}
