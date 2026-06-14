#include "semantic.h"
#include "common.h"
#include <stdarg.h>

typedef struct JsonBuffer {
    char* data;
    size_t len;
    size_t cap;
} JsonBuffer;

typedef struct SemanticAnalyzer {
    SemanticResult* result;
    int loop_depth;
} SemanticAnalyzer;

static void semantic_visit_stmt(SemanticAnalyzer* analyzer, ASTNode* node);
static SymbolType semantic_eval_expr(SemanticAnalyzer* analyzer, ASTNode* node);

static JsonBuffer* jb_create(void) {
    JsonBuffer* jb = (JsonBuffer*)safe_malloc(sizeof(JsonBuffer));
    jb->cap = 4096;
    jb->len = 0;
    jb->data = (char*)safe_malloc(jb->cap);
    jb->data[0] = '\0';
    return jb;
}

static void jb_reserve(JsonBuffer* jb, size_t extra) {
    while (jb->len + extra + 1 > jb->cap) {
        jb->cap *= 2;
        jb->data = (char*)safe_realloc(jb->data, jb->cap);
    }
}

static void jb_append(JsonBuffer* jb, const char* s) {
    if (!s) s = "";
    size_t n = strlen(s);
    jb_reserve(jb, n);
    memcpy(jb->data + jb->len, s, n + 1);
    jb->len += n;
}

static void jb_appendf(JsonBuffer* jb, const char* fmt, ...) {
    char temp[1024];
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(temp, sizeof(temp), fmt, args);
    va_end(args);
    if (n < 0) return;
    if ((size_t)n < sizeof(temp)) {
        jb_append(jb, temp);
        return;
    }
    char* buf = (char*)safe_malloc((size_t)n + 1);
    va_start(args, fmt);
    vsnprintf(buf, (size_t)n + 1, fmt, args);
    va_end(args);
    jb_append(jb, buf);
    free(buf);
}

static char* jb_finish(JsonBuffer* jb) {
    char* out = jb->data;
    free(jb);
    return out;
}

static void json_escape_append(JsonBuffer* jb, const char* s) {
    if (!s) return;
    for (; *s; ++s) {
        switch (*s) {
            case '"': jb_append(jb, "\\\""); break;
            case '\\': jb_append(jb, "\\\\"); break;
            case '\n': jb_append(jb, "\\n"); break;
            case '\r': jb_append(jb, "\\r"); break;
            case '\t': jb_append(jb, "\\t"); break;
            default:
                if ((unsigned char)*s < 32) jb_append(jb, " ");
                else {
                    char c[2] = {*s, '\0'};
                    jb_append(jb, c);
                }
        }
    }
}

const char* semantic_error_type_to_string(SemanticErrorType type) {
    switch (type) {
        case SEM_ERROR_REDECLARED: return "E_REDECLARED";
        case SEM_ERROR_UNDEFINED: return "E_UNDEFINED";
        case SEM_ERROR_UNINITIALIZED: return "W_UNINITIALIZED";
        case SEM_ERROR_TYPE_MISMATCH: return "E_TYPE_MISMATCH";
        case SEM_ERROR_INVALID_OPERAND: return "E_INVALID_OPERAND";
        case SEM_ERROR_INVALID_CONDITION: return "E_INVALID_CONDITION";
        case SEM_ERROR_INVALID_BREAK: return "E_INVALID_BREAK";
        case SEM_ERROR_INVALID_CONTINUE: return "E_INVALID_CONTINUE";
        case SEM_ERROR_INVALID_DECLARATION: return "E_INVALID_DECLARATION";
        case SEM_WARNING_IMPLICIT_DECLARATION: return "W_IMPLICIT_DECLARATION";
        default: return "E_UNKNOWN";
    }
}

const char* semantic_severity_to_string(SemanticSeverity severity) {
    return severity == SEM_SEVERITY_WARNING ? "warning" : "error";
}

static void add_semantic_error(SemanticAnalyzer* analyzer,
                               SemanticErrorType type,
                               SemanticSeverity severity,
                               int line,
                               int column,
                               const char* name,
                               const char* fmt,
                               ...) {
    if (!analyzer || !analyzer->result) return;

    char msg[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(msg, sizeof(msg), fmt, args);
    va_end(args);

    SemanticError* error = (SemanticError*)safe_malloc(sizeof(SemanticError));
    error->type = type;
    error->severity = severity;
    error->line = line;
    error->column = column;
    error->name = safe_strdup(name ? name : "");
    error->message = safe_strdup(msg);
    error->next = NULL;

    if (!analyzer->result->errors) {
        analyzer->result->errors = error;
    } else {
        SemanticError* p = analyzer->result->errors;
        while (p->next) p = p->next;
        p->next = error;
    }

    if (severity == SEM_SEVERITY_WARNING) analyzer->result->warning_count++;
    else analyzer->result->error_count++;
}

static int type_is_condition_ok(SymbolType type) {
    return type == SYM_TYPE_UNKNOWN || type == SYM_TYPE_ERROR || symbol_type_is_numeric(type);
}

static SymbolType result_type_for_arithmetic(SymbolType a, SymbolType b) {
    if (a == SYM_TYPE_ERROR || b == SYM_TYPE_ERROR) return SYM_TYPE_ERROR;
    if (a == SYM_TYPE_UNKNOWN || b == SYM_TYPE_UNKNOWN) return SYM_TYPE_UNKNOWN;
    if (!symbol_type_is_numeric(a) || !symbol_type_is_numeric(b)) return SYM_TYPE_ERROR;
    if (a == SYM_TYPE_FLOAT || b == SYM_TYPE_FLOAT) return SYM_TYPE_FLOAT;
    return SYM_TYPE_INT;
}

static void semantic_declare(SemanticAnalyzer* analyzer, ASTNode* node) {
    SymbolType decl_type = symbol_type_from_token(node->data.decl_stmt.var_type);
    const char* name = node->data.decl_stmt.identifier;

    if (decl_type == SYM_TYPE_VOID) {
        add_semantic_error(analyzer, SEM_ERROR_INVALID_DECLARATION, SEM_SEVERITY_ERROR,
                           node->line, node->column, name,
                           "变量 '%s' 不能声明为 void 类型", name);
    }

    Symbol* existed = symtab_lookup_current(analyzer->result->symbols, name);
    if (existed) {
        add_semantic_error(analyzer, SEM_ERROR_REDECLARED, SEM_SEVERITY_ERROR,
                           node->line, node->column, name,
                           "变量 '%s' 重复定义；第一次定义在第 %d 行", name, existed->line);
        if (node->data.decl_stmt.initializer) {
            semantic_eval_expr(analyzer, node->data.decl_stmt.initializer);
        }
        return;
    }

    SymbolType init_type = SYM_TYPE_UNKNOWN;
    int initialized = node->data.decl_stmt.initializer != NULL;
    if (node->data.decl_stmt.initializer) {
        init_type = semantic_eval_expr(analyzer, node->data.decl_stmt.initializer);
        if (!symbol_type_can_assign(decl_type, init_type)) {
            add_semantic_error(analyzer, SEM_ERROR_TYPE_MISMATCH, SEM_SEVERITY_ERROR,
                               node->line, node->column, name,
                               "变量 '%s' 初始化类型不匹配：左侧为 %s，右侧为 %s",
                               name, symbol_type_to_string(decl_type), symbol_type_to_string(init_type));
        }
    }

    symtab_declare(analyzer->result->symbols, name, decl_type, SYM_KIND_VARIABLE,
                   node->line, node->column, initialized, 0, "declaration");
}

static void semantic_assign(SemanticAnalyzer* analyzer, const char* name, ASTNode* expr, int line, int column) {
    SymbolType rhs = semantic_eval_expr(analyzer, expr);
    Symbol* sym = symtab_lookup(analyzer->result->symbols, name);

    if (!sym) {
        /* B 同学当前 parser 对无声明脚本也能生成 AST。为了让符号表可视化有内容，
           这里把第一次出现在赋值号左侧的变量作为“隐式变量”加入符号表，同时给 warning。 */
        SymbolType inferred = rhs == SYM_TYPE_UNKNOWN || rhs == SYM_TYPE_ERROR ? SYM_TYPE_UNKNOWN : rhs;
        /* 隐式变量放在全局作用域，适配 B 同学当前“无声明脚本式赋值”的语法。 */
        Scope* saved_scope = analyzer->result->symbols->current;
        analyzer->result->symbols->current = analyzer->result->symbols->root;
        sym = symtab_declare(analyzer->result->symbols, name, inferred, SYM_KIND_VARIABLE,
                             line, column, 1, 1, "implicit assignment");
        analyzer->result->symbols->current = saved_scope;
        add_semantic_error(analyzer, SEM_WARNING_IMPLICIT_DECLARATION, SEM_SEVERITY_WARNING,
                           line, column, name,
                           "变量 '%s' 未显式声明，已按第一次赋值自动加入符号表，推断类型为 %s",
                           name, symbol_type_to_string(inferred));
        return;
    }

    if (!symbol_type_can_assign(sym->type, rhs)) {
        add_semantic_error(analyzer, SEM_ERROR_TYPE_MISMATCH, SEM_SEVERITY_ERROR,
                           line, column, name,
                           "变量 '%s' 赋值类型不匹配：左侧为 %s，右侧为 %s",
                           name, symbol_type_to_string(sym->type), symbol_type_to_string(rhs));
    }
    sym->initialized = 1;
}

static void semantic_visit_stmt(SemanticAnalyzer* analyzer, ASTNode* node) {
    if (!node) return;

    switch (node->type) {
        case NODE_PROGRAM:
            if (node->data.program.statements) {
                semantic_visit_stmt(analyzer, node->data.program.statements);
            }
            break;

        case NODE_STATEMENT_LIST:
            if (node->data.stmt_list.head) {
                semantic_visit_stmt(analyzer, node->data.stmt_list.head);
            }
            if (node->data.stmt_list.tail) {
                semantic_visit_stmt(analyzer, node->data.stmt_list.tail);
            }
            break;

        case NODE_DECL_STMT:
            semantic_declare(analyzer, node);
            break;

        case NODE_ASSIGN_STMT:
            if (node->data.assign_stmt.identifier) {
                semantic_eval_expr(analyzer, node->data.assign_stmt.expression);
                semantic_assign(analyzer, node->data.assign_stmt.identifier,
                                node->data.assign_stmt.expression,
                                node->line, node->column);
            }
            break;

        case NODE_IF_STMT:
            if (node->data.if_stmt.then_branch) {
                symtab_enter_scope(analyzer->result->symbols);
                semantic_visit_stmt(analyzer, node->data.if_stmt.then_branch);
                symtab_exit_scope(analyzer->result->symbols);
            }
            if (node->data.if_stmt.else_branch) {
                symtab_enter_scope(analyzer->result->symbols);
                semantic_visit_stmt(analyzer, node->data.if_stmt.else_branch);
                symtab_exit_scope(analyzer->result->symbols);
            }
            break;

        case NODE_WHILE_STMT:
            analyzer->loop_depth++;
            if (node->data.while_stmt.body) {
                symtab_enter_scope(analyzer->result->symbols);
                semantic_visit_stmt(analyzer, node->data.while_stmt.body);
                symtab_exit_scope(analyzer->result->symbols);
            }
            analyzer->loop_depth--;
            break;

        case NODE_FOR_STMT:
            symtab_enter_scope(analyzer->result->symbols);
            if (node->data.for_stmt.init)
                semantic_visit_stmt(analyzer, node->data.for_stmt.init);
            if (node->data.for_stmt.update)
                semantic_visit_stmt(analyzer, node->data.for_stmt.update);
            analyzer->loop_depth++;
            if (node->data.for_stmt.body) {
                symtab_enter_scope(analyzer->result->symbols);
                semantic_visit_stmt(analyzer, node->data.for_stmt.body);
                symtab_exit_scope(analyzer->result->symbols);
            }
            analyzer->loop_depth--;
            symtab_exit_scope(analyzer->result->symbols);
            break;

        case NODE_BREAK_STMT:
        case NODE_CONTINUE_STMT:
            break;

        case NODE_RETURN_STMT:
            break;

        case NODE_WRITE_STMT:
            break;

        case NODE_READ_STMT:
            if (node->data.read_stmt.identifier) {
                Symbol* sym = symtab_lookup(analyzer->result->symbols, node->data.read_stmt.identifier);
                if (sym) sym->initialized = 1;
            }
            break;

        default:
            break;
    }

    if (node->next) {
        semantic_visit_stmt(analyzer, node->next);
    }
}

static SymbolType semantic_eval_expr(SemanticAnalyzer* analyzer, ASTNode* node) {
    if (!node) return SYM_TYPE_UNKNOWN;

    switch (node->type) {
        case NODE_EXPR_LITERAL:
            return symbol_type_from_token(node->data.literal_expr.literal_type);

        case NODE_EXPR_IDENTIFIER: {
            const char* name = node->data.identifier_expr.name;
            Symbol* sym = symtab_lookup(analyzer->result->symbols, name);
            if (!sym) {
                add_semantic_error(analyzer, SEM_ERROR_UNDEFINED, SEM_SEVERITY_ERROR,
                                   node->line, node->column, name,
                                   "变量 '%s' 未定义", name);
                return SYM_TYPE_ERROR;
            }
            if (!sym->initialized) {
                add_semantic_error(analyzer, SEM_ERROR_UNINITIALIZED, SEM_SEVERITY_WARNING,
                                   node->line, node->column, name,
                                   "变量 '%s' 可能在初始化前被使用", name);
            }
            return sym->type;
        }

        case NODE_EXPR_UNARY: {
            SymbolType t = semantic_eval_expr(analyzer, node->data.unary_expr.operand);
            if (node->data.unary_expr.op == TOKEN_LOGICAL_NOT) {
                if (!type_is_condition_ok(t)) {
                    add_semantic_error(analyzer, SEM_ERROR_INVALID_OPERAND, SEM_SEVERITY_ERROR,
                                       node->line, node->column, "",
                                       "逻辑非操作数类型无效：%s", symbol_type_to_string(t));
                    return SYM_TYPE_ERROR;
                }
                return SYM_TYPE_INT;
            }
            if (!symbol_type_is_numeric(t) && t != SYM_TYPE_UNKNOWN && t != SYM_TYPE_ERROR) {
                add_semantic_error(analyzer, SEM_ERROR_INVALID_OPERAND, SEM_SEVERITY_ERROR,
                                   node->line, node->column, "",
                                   "一元运算操作数必须是数值类型，当前为 %s", symbol_type_to_string(t));
                return SYM_TYPE_ERROR;
            }
            return t;
        }

        case NODE_EXPR_BINARY: {
            int op = node->data.binary_expr.op;
            if (op == TOKEN_OPERATOR_ASSIGN) {
                ASTNode* left = node->data.binary_expr.left;
                if (!left || left->type != NODE_EXPR_IDENTIFIER) {
                    add_semantic_error(analyzer, SEM_ERROR_INVALID_OPERAND, SEM_SEVERITY_ERROR,
                                       node->line, node->column, "",
                                       "赋值表达式左侧必须是变量名");
                    semantic_eval_expr(analyzer, node->data.binary_expr.right);
                    return SYM_TYPE_ERROR;
                }
                semantic_assign(analyzer, left->data.identifier_expr.name,
                                node->data.binary_expr.right, left->line, left->column);
                Symbol* sym = symtab_lookup(analyzer->result->symbols, left->data.identifier_expr.name);
                return sym ? sym->type : SYM_TYPE_ERROR;
            }

            SymbolType lt = semantic_eval_expr(analyzer, node->data.binary_expr.left);
            SymbolType rt = semantic_eval_expr(analyzer, node->data.binary_expr.right);

            if (op == TOKEN_OPERATOR_PLUS || op == TOKEN_OPERATOR_MINUS ||
                op == TOKEN_OPERATOR_MULTIPLY || op == TOKEN_OPERATOR_DIVIDE ||
                op == TOKEN_OPERATOR_MOD) {
                if (op == TOKEN_OPERATOR_MOD && (lt == SYM_TYPE_FLOAT || rt == SYM_TYPE_FLOAT)) {
                    add_semantic_error(analyzer, SEM_ERROR_INVALID_OPERAND, SEM_SEVERITY_ERROR,
                                       node->line, node->column, "",
                                       "取模运算 %% 的两个操作数必须是整数类型");
                    return SYM_TYPE_ERROR;
                }
                SymbolType r = result_type_for_arithmetic(lt, rt);
                if (r == SYM_TYPE_ERROR) {
                    add_semantic_error(analyzer, SEM_ERROR_INVALID_OPERAND, SEM_SEVERITY_ERROR,
                                       node->line, node->column, "",
                                       "算术运算操作数类型无效：%s 和 %s",
                                       symbol_type_to_string(lt), symbol_type_to_string(rt));
                }
                return r;
            }

            if (op == TOKEN_COMPARISON_EQUAL || op == TOKEN_COMPARISON_NOT_EQUAL ||
                op == TOKEN_COMPARISON_LESS || op == TOKEN_COMPARISON_GREATER ||
                op == TOKEN_COMPARISON_LESS_EQUAL || op == TOKEN_COMPARISON_GREATER_EQUAL) {
                if ((lt == SYM_TYPE_STRING || rt == SYM_TYPE_STRING) && lt != rt) {
                    add_semantic_error(analyzer, SEM_ERROR_TYPE_MISMATCH, SEM_SEVERITY_ERROR,
                                       node->line, node->column, "",
                                       "比较运算两侧类型不兼容：%s 和 %s",
                                       symbol_type_to_string(lt), symbol_type_to_string(rt));
                }
                return SYM_TYPE_INT;
            }

            if (op == TOKEN_LOGICAL_AND || op == TOKEN_LOGICAL_OR) {
                if (!type_is_condition_ok(lt) || !type_is_condition_ok(rt)) {
                    add_semantic_error(analyzer, SEM_ERROR_INVALID_OPERAND, SEM_SEVERITY_ERROR,
                                       node->line, node->column, "",
                                       "逻辑运算操作数类型无效：%s 和 %s",
                                       symbol_type_to_string(lt), symbol_type_to_string(rt));
                }
                return SYM_TYPE_INT;
            }
            return SYM_TYPE_UNKNOWN;
        }

        case NODE_ASSIGN_STMT:
            semantic_assign(analyzer, node->data.assign_stmt.identifier, node->data.assign_stmt.expression,
                            node->line, node->column);
            return SYM_TYPE_UNKNOWN;

        default:
            return SYM_TYPE_UNKNOWN;
    }
}

SemanticResult* semantic_analyze(ASTNode* root) {
    SemanticResult* result = (SemanticResult*)safe_malloc(sizeof(SemanticResult));
    result->symbols = symtab_create();
    result->errors = NULL;
    result->error_count = 0;
    result->warning_count = 0;
    result->ok = 1;

    SemanticAnalyzer analyzer;
    analyzer.result = result;
    analyzer.loop_depth = 0;

    /* 如果 AST 为 NULL，直接返回空结果 */
    if (root == NULL) {
        return result;
    }

    semantic_visit_stmt(&analyzer, root);
    result->ok = (result->error_count == 0);
    return result;
}

void semantic_result_destroy(SemanticResult* result) {
    if (!result) return;
    SemanticError* err = result->errors;
    while (err) {
        SemanticError* next = err->next;
        free(err->name);
        free(err->message);
        free(err);
        err = next;
    }
    symtab_destroy(result->symbols);
    free(result);
}

char* semantic_errors_to_json(SemanticResult* result) {
    JsonBuffer* jb = jb_create();
    jb_append(jb, "[");
    int first = 1;
    for (SemanticError* e = result ? result->errors : NULL; e; e = e->next) {
        if (!first) jb_append(jb, ",");
        first = 0;
        jb_append(jb, "{");
        jb_append(jb, "\"code\":\""); json_escape_append(jb, semantic_error_type_to_string(e->type)); jb_append(jb, "\",");
        jb_append(jb, "\"severity\":\""); json_escape_append(jb, semantic_severity_to_string(e->severity)); jb_append(jb, "\",");
        jb_appendf(jb, "\"line\":%d,\"column\":%d,", e->line, e->column);
        jb_append(jb, "\"name\":\""); json_escape_append(jb, e->name); jb_append(jb, "\",");
        jb_append(jb, "\"message\":\""); json_escape_append(jb, e->message); jb_append(jb, "\"");
        jb_append(jb, "}");
    }
    jb_append(jb, "]");
    return jb_finish(jb);
}

char* semantic_result_to_json(SemanticResult* result) {
    JsonBuffer* jb = jb_create();
    jb_appendf(jb, "{\"ok\":%s,\"error_count\":%d,\"warning_count\":%d,",
               result && result->ok ? "true" : "false",
               result ? result->error_count : 0,
               result ? result->warning_count : 0);

    jb_append(jb, "\"symbol_table\":");
    char* sym_json = symtab_to_json(result ? result->symbols : NULL);
    jb_append(jb, sym_json);
    free(sym_json);

    jb_append(jb, ",\"semantic_errors\":[");
    int first = 1;
    for (SemanticError* e = result ? result->errors : NULL; e; e = e->next) {
        if (!first) jb_append(jb, ",");
        first = 0;
        jb_append(jb, "{");
        jb_append(jb, "\"code\":\""); json_escape_append(jb, semantic_error_type_to_string(e->type)); jb_append(jb, "\",");
        jb_append(jb, "\"severity\":\""); json_escape_append(jb, semantic_severity_to_string(e->severity)); jb_append(jb, "\",");
        jb_appendf(jb, "\"line\":%d,\"column\":%d,", e->line, e->column);
        jb_append(jb, "\"name\":\""); json_escape_append(jb, e->name); jb_append(jb, "\",");
        jb_append(jb, "\"message\":\""); json_escape_append(jb, e->message); jb_append(jb, "\"");
        jb_append(jb, "}");
    }
    jb_append(jb, "]}");
    return jb_finish(jb);
}

void semantic_print_result(SemanticResult* result) {
    char* json = semantic_result_to_json(result);
    printf("%s\n", json);
    free(json);
}
