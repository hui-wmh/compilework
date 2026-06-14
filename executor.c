#include "executor.h"
#include "common.h"
#include <stdarg.h>
#include <math.h>

/* ============================================================
 * Internal types
 * ============================================================ */

typedef struct RuntimeScope {
    int level;
    RuntimeVar* variables;
    struct RuntimeScope* parent;
} RuntimeScope;

typedef struct Executor {
    RuntimeScope* root_scope;
    RuntimeScope* current_scope;
    int scope_level;

    /* output buffer */
    char* output;
    size_t output_len;
    size_t output_cap;

    /* execution trace */
    ExecutionStep* steps_head;
    ExecutionStep* steps_tail;
    int step_count;

    /* errors */
    RuntimeErrorInfo* errors;
    int error_count;

    /* input buffer for read statements */
    char** input_lines;
    int input_line_count;
    int input_pos;

    /* flow control */
    int break_flag;
    int continue_flag;
    int return_flag;
    RuntimeValue return_value;
} Executor;

/* ============================================================
 * JsonBuffer (same pattern as semantic.c)
 * ============================================================ */

typedef struct JsonBuffer {
    char* data;
    size_t len;
    size_t cap;
} JsonBuffer;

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
            case '"':  jb_append(jb, "\\\""); break;
            case '\\': jb_append(jb, "\\\\"); break;
            case '\n': jb_append(jb, "\\n"); break;
            case '\r': jb_append(jb, "\\r"); break;
            case '\t': jb_append(jb, "\\t"); break;
            default:
                if ((unsigned char)*s < 32) jb_append(jb, " ");
                else jb_appendf(jb, "%c", *s);
                break;
        }
    }
}

/* ============================================================
 * RuntimeValue utilities
 * ============================================================ */

const char* runtime_type_to_string(RuntimeType type) {
    switch (type) {
        case RT_INT:        return "int";
        case RT_FLOAT:      return "float";
        case RT_CHAR:       return "char";
        case RT_STRING:     return "string";
        case RT_VOID:       return "void";
        case RT_UNDEFINED:  return "undefined";
        default:            return "unknown";
    }
}

RuntimeValue runtime_value_undefined(void) {
    RuntimeValue v;
    memset(&v, 0, sizeof(v));
    v.type = RT_UNDEFINED;
    return v;
}

RuntimeValue runtime_value_int(int val) {
    RuntimeValue v;
    memset(&v, 0, sizeof(v));
    v.type = RT_INT;
    v.int_val = val;
    return v;
}

RuntimeValue runtime_value_float(double val) {
    RuntimeValue v;
    memset(&v, 0, sizeof(v));
    v.type = RT_FLOAT;
    v.float_val = val;
    return v;
}

RuntimeValue runtime_value_char(char val) {
    RuntimeValue v;
    memset(&v, 0, sizeof(v));
    v.type = RT_CHAR;
    v.char_val = val;
    return v;
}

RuntimeValue runtime_value_string(const char* val) {
    RuntimeValue v;
    memset(&v, 0, sizeof(v));
    v.type = RT_STRING;
    v.string_val = safe_strdup(val);
    return v;
}

int runtime_value_is_truthy(RuntimeValue val) {
    switch (val.type) {
        case RT_INT:    return val.int_val != 0;
        case RT_FLOAT:  return val.float_val != 0.0;
        case RT_CHAR:   return val.char_val != '\0';
        case RT_STRING: return val.string_val != NULL && val.string_val[0] != '\0';
        default:        return 0;
    }
}

static RuntimeValue copy_runtime_value(RuntimeValue val) {
    RuntimeValue copy = val;
    if (val.type == RT_STRING && val.string_val) {
        copy.string_val = safe_strdup(val.string_val);
    }
    return copy;
}

static void free_runtime_value(RuntimeValue* val) {
    if (val->type == RT_STRING && val->string_val) {
        free(val->string_val);
        val->string_val = NULL;
    }
}

static char* runtime_value_to_string(RuntimeValue val) {
    char buf[128];
    switch (val.type) {
        case RT_INT:
            snprintf(buf, sizeof(buf), "%d", val.int_val);
            return safe_strdup(buf);
        case RT_FLOAT:
            snprintf(buf, sizeof(buf), "%g", val.float_val);
            return safe_strdup(buf);
        case RT_CHAR:
            snprintf(buf, sizeof(buf), "'%c'", val.char_val);
            return safe_strdup(buf);
        case RT_STRING:
            return safe_strdup(val.string_val ? val.string_val : "");
        case RT_VOID:
            return safe_strdup("void");
        case RT_UNDEFINED:
            return safe_strdup("undefined");
        default:
            return safe_strdup("unknown");
    }
}

/* Coerce value to target declared type */
static RuntimeValue coerce_to_type(RuntimeValue val, TokenType target_type) {
    switch (target_type) {
        case TOKEN_KEYWORD_INT:
            switch (val.type) {
                case RT_INT:   return val;
                case RT_FLOAT: return runtime_value_int((int)val.float_val);
                case RT_CHAR:  return runtime_value_int((int)val.char_val);
                default:       return runtime_value_int(0);
            }
        case TOKEN_KEYWORD_FLOAT:
            switch (val.type) {
                case RT_INT:   return runtime_value_float((double)val.int_val);
                case RT_FLOAT: return val;
                case RT_CHAR:  return runtime_value_float((double)val.char_val);
                default:       return runtime_value_float(0.0);
            }
        case TOKEN_KEYWORD_CHAR:
            switch (val.type) {
                case RT_INT:   return runtime_value_char((char)val.int_val);
                case RT_FLOAT: return runtime_value_char((char)val.float_val);
                case RT_CHAR:  return val;
                default:       return runtime_value_char('\0');
            }
        default:
            return val;
    }
}

/* Default value for a declared type (uninitialized) */
static RuntimeValue default_value_for_type(TokenType type) {
    switch (type) {
        case TOKEN_KEYWORD_INT:   return runtime_value_int(0);
        case TOKEN_KEYWORD_FLOAT: return runtime_value_float(0.0);
        case TOKEN_KEYWORD_CHAR:  return runtime_value_char('\0');
        default:                  return runtime_value_undefined();
    }
}

/* ============================================================
 * RuntimeVar utilities
 * ============================================================ */

static RuntimeVar* copy_runtime_var(RuntimeVar* var) {
    RuntimeVar* copy = (RuntimeVar*)safe_malloc(sizeof(RuntimeVar));
    copy->name = safe_strdup(var->name);
    copy->value = copy_runtime_value(var->value);
    copy->next = NULL;
    return copy;
}

static void free_runtime_var_list(RuntimeVar* head) {
    while (head) {
        RuntimeVar* next = head->next;
        free(head->name);
        free_runtime_value(&head->value);
        free(head);
        head = next;
    }
}

/* ============================================================
 * Executor creation / destruction
 * ============================================================ */

static Executor* executor_create(void) {
    Executor* exec = (Executor*)safe_malloc(sizeof(Executor));
    memset(exec, 0, sizeof(Executor));

    exec->root_scope = (RuntimeScope*)safe_malloc(sizeof(RuntimeScope));
    exec->root_scope->level = 0;
    exec->root_scope->variables = NULL;
    exec->root_scope->parent = NULL;

    exec->current_scope = exec->root_scope;
    exec->scope_level = 0;

    exec->output_cap = 256;
    exec->output = (char*)safe_malloc(exec->output_cap);
    exec->output[0] = '\0';
    exec->output_len = 0;

    exec->steps_head = NULL;
    exec->steps_tail = NULL;
    exec->step_count = 0;

    exec->errors = NULL;
    exec->error_count = 0;

    exec->input_lines = NULL;
    exec->input_line_count = 0;
    exec->input_pos = 0;

    exec->break_flag = 0;
    exec->continue_flag = 0;
    exec->return_flag = 0;
    exec->return_value = runtime_value_undefined();

    return exec;
}

static void free_scope_vars(RuntimeScope* scope) {
    free_runtime_var_list(scope->variables);
    scope->variables = NULL;
}

static void executor_destroy(Executor* exec) {
    if (!exec) return;

    /* free all scopes */
    RuntimeScope* scope = exec->current_scope;
    while (scope) {
        RuntimeScope* parent = scope->parent;
        free_scope_vars(scope);
        free(scope);
        scope = parent;
    }

    free(exec->output);

    /* free input buffer */
    if (exec->input_lines) {
        for (int i = 0; i < exec->input_line_count; i++) {
            free(exec->input_lines[i]);
        }
        free(exec->input_lines);
    }

    /* free steps */
    ExecutionStep* step = exec->steps_head;
    while (step) {
        ExecutionStep* next = step->next;
        free(step->description);
        free(step->output_delta);
        free_runtime_var_list(step->variables);
        free(step);
        step = next;
    }

    /* free errors */
    RuntimeErrorInfo* err = exec->errors;
    while (err) {
        RuntimeErrorInfo* next = err->next;
        free(err->message);
        free(err);
        err = next;
    }

    free_runtime_value(&exec->return_value);
    free(exec);
}

/* ============================================================
 * Scope management
 * ============================================================ */

static void enter_scope(Executor* exec) {
    RuntimeScope* new_scope = (RuntimeScope*)safe_malloc(sizeof(RuntimeScope));
    new_scope->level = ++exec->scope_level;
    new_scope->variables = NULL;
    new_scope->parent = exec->current_scope;
    exec->current_scope = new_scope;
}

static void exit_scope(Executor* exec) {
    if (exec->current_scope == exec->root_scope) return;
    RuntimeScope* old = exec->current_scope;
    exec->current_scope = old->parent;
    exec->scope_level--;
    free_scope_vars(old);
    free(old);
}

/* ============================================================
 * Variable management
 * ============================================================ */

static RuntimeVar* find_var_in_scope(RuntimeScope* scope, const char* name) {
    RuntimeVar* var = scope->variables;
    while (var) {
        if (strcmp(var->name, name) == 0) return var;
        var = var->next;
    }
    return NULL;
}

static RuntimeVar* find_var(Executor* exec, const char* name) {
    RuntimeScope* scope = exec->current_scope;
    while (scope) {
        RuntimeVar* var = find_var_in_scope(scope, name);
        if (var) return var;
        scope = scope->parent;
    }
    return NULL;
}

static void declare_var(Executor* exec, const char* name, RuntimeValue value) {
    /* check if already in current scope */
    RuntimeVar* existing = find_var_in_scope(exec->current_scope, name);
    if (existing) {
        free_runtime_value(&existing->value);
        existing->value = copy_runtime_value(value);
        return;
    }

    RuntimeVar* var = (RuntimeVar*)safe_malloc(sizeof(RuntimeVar));
    var->name = safe_strdup(name);
    var->value = copy_runtime_value(value);
    var->next = exec->current_scope->variables;
    exec->current_scope->variables = var;
}

static void set_var(Executor* exec, const char* name, RuntimeValue value) {
    RuntimeVar* var = find_var(exec, name);
    if (var) {
        free_runtime_value(&var->value);
        var->value = copy_runtime_value(value);
    } else {
        /* implicit declaration: always declare in root scope so it survives scope exit */
        RuntimeVar* new_var = (RuntimeVar*)safe_malloc(sizeof(RuntimeVar));
        new_var->name = safe_strdup(name);
        new_var->value = copy_runtime_value(value);
        new_var->next = exec->root_scope->variables;
        exec->root_scope->variables = new_var;
    }
}

/* Collect all visible variables (inner scope shadows outer) */
static RuntimeVar* collect_visible_variables(Executor* exec) {
    RuntimeVar* result = NULL;
    RuntimeScope* scope = exec->current_scope;

    while (scope) {
        RuntimeVar* var = scope->variables;
        while (var) {
            /* check if already in result (shadowed) */
            RuntimeVar* existing = result;
            int found = 0;
            while (existing) {
                if (strcmp(existing->name, var->name) == 0) {
                    found = 1;
                    break;
                }
                existing = existing->next;
            }
            if (!found) {
                RuntimeVar* copy = copy_runtime_var(var);
                copy->next = result;
                result = copy;
            }
            var = var->next;
        }
        scope = scope->parent;
    }

    return result;
}

/* ============================================================
 * Output management
 * ============================================================ */

static void append_output(Executor* exec, const char* str) {
    size_t n = strlen(str);
    while (exec->output_len + n + 1 > exec->output_cap) {
        exec->output_cap *= 2;
        exec->output = (char*)safe_realloc(exec->output, exec->output_cap);
    }
    memcpy(exec->output + exec->output_len, str, n + 1);
    exec->output_len += n;
}

/* ============================================================
 * Error management
 * ============================================================ */

static void add_error(Executor* exec, int line, int column, const char* fmt, ...) {
    char buf[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    RuntimeErrorInfo* err = (RuntimeErrorInfo*)safe_malloc(sizeof(RuntimeErrorInfo));
    err->line = line;
    err->column = column;
    err->message = safe_strdup(buf);
    err->next = NULL;

    if (!exec->errors) {
        exec->errors = err;
    } else {
        RuntimeErrorInfo* tail = exec->errors;
        while (tail->next) tail = tail->next;
        tail->next = err;
    }
    exec->error_count++;
}

/* ============================================================
 * Step recording
 * ============================================================ */

static void add_step(Executor* exec, NodeType node_type, int line, int column,
                     const char* description) {
    if (exec->step_count >= MAX_EXECUTION_STEPS) return;

    ExecutionStep* step = (ExecutionStep*)safe_malloc(sizeof(ExecutionStep));
    step->step_number = ++exec->step_count;
    step->node_type = node_type;
    step->line = line;
    step->column = column;
    step->description = safe_strdup(description);
    step->output_delta = safe_strdup(exec->output); /* full output so far */
    step->variables = collect_visible_variables(exec);
    step->next = NULL;

    if (!exec->steps_head) {
        exec->steps_head = step;
        exec->steps_tail = step;
    } else {
        exec->steps_tail->next = step;
        exec->steps_tail = step;
    }
}

/* ============================================================
 * Flow control helpers
 * ============================================================ */

static int flow_active(Executor* exec) {
    return exec->break_flag || exec->continue_flag || exec->return_flag;
}

/* ============================================================
 * Forward declarations
 * ============================================================ */

static RuntimeValue execute_stmt(Executor* exec, ASTNode* node);
static RuntimeValue evaluate_expr(Executor* exec, ASTNode* node);

/* ============================================================
 * Expression evaluation
 * ============================================================ */

static RuntimeValue evaluate_binary_arith(RuntimeValue left, RuntimeValue right, int op) {
    /* promote to float if either side is float */
    int use_float = (left.type == RT_FLOAT || right.type == RT_FLOAT);

    double lv = (left.type == RT_FLOAT) ? left.float_val :
                (left.type == RT_CHAR)   ? (double)left.char_val :
                                           (double)left.int_val;
    double rv = (right.type == RT_FLOAT) ? right.float_val :
                (right.type == RT_CHAR)   ? (double)right.char_val :
                                            (double)right.int_val;

    double result;
    switch (op) {
        case TOKEN_OPERATOR_PLUS:    result = lv + rv; break;
        case TOKEN_OPERATOR_MINUS:   result = lv - rv; break;
        case TOKEN_OPERATOR_MULTIPLY: result = lv * rv; break;
        case TOKEN_OPERATOR_DIVIDE:
            if (rv == 0.0) return runtime_value_undefined(); /* caller checks */
            result = lv / rv;
            break;
        case TOKEN_OPERATOR_MOD:
            if (!use_float) {
                if ((int)rv == 0) return runtime_value_undefined();
                return runtime_value_int((int)lv % (int)rv);
            }
            if (rv == 0.0) return runtime_value_undefined();
            result = fmod(lv, rv);
            break;
        default:
            return runtime_value_undefined();
    }

    if (use_float) return runtime_value_float(result);
    return runtime_value_int((int)result);
}

static RuntimeValue evaluate_binary_compare(RuntimeValue left, RuntimeValue right, int op) {
    double lv = (left.type == RT_FLOAT) ? left.float_val :
                (left.type == RT_CHAR)   ? (double)left.char_val :
                (left.type == RT_STRING) ? 0.0 :
                                           (double)left.int_val;
    double rv = (right.type == RT_FLOAT) ? right.float_val :
                (right.type == RT_CHAR)   ? (double)right.char_val :
                (right.type == RT_STRING) ? 0.0 :
                                            (double)right.int_val;

    int result = 0;
    switch (op) {
        case TOKEN_COMPARISON_EQUAL:      result = (lv == rv); break;
        case TOKEN_COMPARISON_NOT_EQUAL:  result = (lv != rv); break;
        case TOKEN_COMPARISON_LESS:       result = (lv < rv);  break;
        case TOKEN_COMPARISON_GREATER:    result = (lv > rv);  break;
        case TOKEN_COMPARISON_LESS_EQUAL:    result = (lv <= rv); break;
        case TOKEN_COMPARISON_GREATER_EQUAL: result = (lv >= rv); break;
        default: break;
    }
    return runtime_value_int(result);
}

static RuntimeValue evaluate_binary_logical(RuntimeValue left, RuntimeValue right, int op) {
    int lv = runtime_value_is_truthy(left);
    int rv = runtime_value_is_truthy(right);

    switch (op) {
        case TOKEN_LOGICAL_AND: return runtime_value_int(lv && rv);
        case TOKEN_LOGICAL_OR:  return runtime_value_int(lv || rv);
        default: return runtime_value_int(0);
    }
}

static RuntimeValue evaluate_expr(Executor* exec, ASTNode* node) {
    if (!node) return runtime_value_undefined();

    switch (node->type) {
    case NODE_EXPR_LITERAL: {
        switch (node->data.literal_expr.literal_type) {
            case TOKEN_INTEGER:
                return runtime_value_int(node->data.literal_expr.value.int_val);
            case TOKEN_FLOAT:
                return runtime_value_float(node->data.literal_expr.value.float_val);
            case TOKEN_STRING:
                return runtime_value_string(node->data.literal_expr.value.str_val);
            case TOKEN_CHAR:
                return runtime_value_char(node->data.literal_expr.value.char_val);
            default:
                return runtime_value_undefined();
        }
    }

    case NODE_EXPR_IDENTIFIER: {
        RuntimeVar* var = find_var(exec, node->data.identifier_expr.name);
        if (!var) {
            add_error(exec, node->line, node->column,
                      "Undefined variable: %s", node->data.identifier_expr.name);
            return runtime_value_undefined();
        }
        return copy_runtime_value(var->value);
    }

    case NODE_EXPR_BINARY: {
        int op = node->data.binary_expr.op;

        /* Assignment expression: left = right */
        if (op == TOKEN_OPERATOR_ASSIGN) {
            RuntimeValue val = evaluate_expr(exec, node->data.binary_expr.right);
            ASTNode* left = node->data.binary_expr.left;

            if (left->type == NODE_EXPR_IDENTIFIER) {
                set_var(exec, left->data.identifier_expr.name, val);
            } else {
                add_error(exec, node->line, node->column,
                          "Invalid assignment target");
            }
            return val;
        }

        RuntimeValue left = evaluate_expr(exec, node->data.binary_expr.left);
        RuntimeValue right = evaluate_expr(exec, node->data.binary_expr.right);

        /* Arithmetic operators */
        if (op == TOKEN_OPERATOR_PLUS || op == TOKEN_OPERATOR_MINUS ||
            op == TOKEN_OPERATOR_MULTIPLY || op == TOKEN_OPERATOR_DIVIDE ||
            op == TOKEN_OPERATOR_MOD) {
            RuntimeValue result = evaluate_binary_arith(left, right, op);
            if (result.type == RT_UNDEFINED) {
                if (op == TOKEN_OPERATOR_DIVIDE || op == TOKEN_OPERATOR_MOD) {
                    add_error(exec, node->line, node->column,
                              "Division by zero");
                } else {
                    add_error(exec, node->line, node->column,
                              "Invalid operands for arithmetic operation");
                }
            }
            free_runtime_value(&left);
            free_runtime_value(&right);
            return result;
        }

        /* Comparison operators */
        if (op >= TOKEN_COMPARISON_EQUAL && op <= TOKEN_COMPARISON_GREATER_EQUAL) {
            RuntimeValue result = evaluate_binary_compare(left, right, op);
            free_runtime_value(&left);
            free_runtime_value(&right);
            return result;
        }

        /* Logical operators */
        if (op == TOKEN_LOGICAL_AND || op == TOKEN_LOGICAL_OR) {
            RuntimeValue result = evaluate_binary_logical(left, right, op);
            free_runtime_value(&left);
            free_runtime_value(&right);
            return result;
        }

        free_runtime_value(&left);
        free_runtime_value(&right);
        add_error(exec, node->line, node->column,
                  "Unsupported binary operator");
        return runtime_value_undefined();
    }

    case NODE_EXPR_UNARY: {
        RuntimeValue operand = evaluate_expr(exec, node->data.unary_expr.operand);
        int op = node->data.unary_expr.op;

        switch (op) {
            case TOKEN_OPERATOR_MINUS:
                if (operand.type == RT_FLOAT)
                    return runtime_value_float(-operand.float_val);
                if (operand.type == RT_INT)
                    return runtime_value_int(-operand.int_val);
                add_error(exec, node->line, node->column,
                          "Invalid operand for unary minus");
                return runtime_value_undefined();

            case TOKEN_LOGICAL_NOT:
                return runtime_value_int(!runtime_value_is_truthy(operand));

            default:
                add_error(exec, node->line, node->column,
                          "Unsupported unary operator");
                return runtime_value_undefined();
        }
    }

    case NODE_EXPR_CALL:
        add_error(exec, node->line, node->column,
                  "Function calls are not supported");
        return runtime_value_undefined();

    case NODE_EXPR_ARRAY_ACCESS:
        add_error(exec, node->line, node->column,
                  "Array access is not supported");
        return runtime_value_undefined();

    case NODE_EXPR_STRUCT_ACCESS:
        add_error(exec, node->line, node->column,
                  "Struct access is not supported");
        return runtime_value_undefined();

    default:
        return runtime_value_undefined();
    }
}

/* ============================================================
 * Statement execution
 * ============================================================ */

static const char* node_type_to_string(NodeType type) {
    switch (type) {
        case NODE_PROGRAM:          return "Program";
        case NODE_STATEMENT_LIST:   return "StatementList";
        case NODE_DECL_STMT:        return "DeclStmt";
        case NODE_ASSIGN_STMT:      return "AssignStmt";
        case NODE_IF_STMT:          return "IfStmt";
        case NODE_WHILE_STMT:       return "WhileStmt";
        case NODE_READ_STMT:        return "ReadStmt";
        case NODE_WRITE_STMT:       return "WriteStmt";
        case NODE_BREAK_STMT:       return "BreakStmt";
        case NODE_CONTINUE_STMT:    return "ContinueStmt";
        case NODE_RETURN_STMT:      return "ReturnStmt";
        case NODE_FOR_STMT:         return "ForStmt";
        case NODE_EXPR_BINARY:      return "BinaryExpr";
        case NODE_EXPR_UNARY:       return "UnaryExpr";
        case NODE_EXPR_LITERAL:     return "LiteralExpr";
        case NODE_EXPR_IDENTIFIER:  return "IdentifierExpr";
        case NODE_EXPR_CALL:        return "CallExpr";
        case NODE_EXPR_ARRAY_ACCESS: return "ArrayAccess";
        case NODE_EXPR_STRUCT_ACCESS: return "StructAccess";
        default:                    return "Unknown";
    }
}

static RuntimeValue execute_stmt(Executor* exec, ASTNode* node) {
    if (!node) return runtime_value_undefined();

    /* step limit check */
    if (exec->step_count >= MAX_EXECUTION_STEPS) {
        if (exec->error_count == 0 ||
            exec->errors == NULL ||
            exec->step_count == MAX_EXECUTION_STEPS) {
            add_error(exec, node->line, node->column,
                      "Execution step limit exceeded (%d steps)", MAX_EXECUTION_STEPS);
        }
        return runtime_value_undefined();
    }

    switch (node->type) {

    case NODE_PROGRAM: {
        return execute_stmt(exec, node->data.program.statements);
    }

    case NODE_STATEMENT_LIST: {
        execute_stmt(exec, node->data.stmt_list.head);
        if (flow_active(exec)) return runtime_value_undefined();
        if (node->data.stmt_list.tail) {
            execute_stmt(exec, node->data.stmt_list.tail);
        }
        return runtime_value_undefined();
    }

    case NODE_DECL_STMT: {
        RuntimeValue val;
        if (node->data.decl_stmt.initializer) {
            val = evaluate_expr(exec, node->data.decl_stmt.initializer);
            val = coerce_to_type(val, node->data.decl_stmt.var_type);
        } else {
            val = default_value_for_type(node->data.decl_stmt.var_type);
        }

        declare_var(exec, node->data.decl_stmt.identifier, val);

        /* build description */
        char* val_str = runtime_value_to_string(val);
        char desc[256];
        const char* type_kw = "";
        switch (node->data.decl_stmt.var_type) {
            case TOKEN_KEYWORD_INT:   type_kw = "int"; break;
            case TOKEN_KEYWORD_FLOAT: type_kw = "float"; break;
            case TOKEN_KEYWORD_CHAR:  type_kw = "char"; break;
            case TOKEN_KEYWORD_VOID:  type_kw = "void"; break;
            default: type_kw = "var"; break;
        }
        if (node->data.decl_stmt.initializer) {
            snprintf(desc, sizeof(desc), "%s %s = %s", type_kw,
                     node->data.decl_stmt.identifier, val_str);
        } else {
            snprintf(desc, sizeof(desc), "%s %s", type_kw,
                     node->data.decl_stmt.identifier);
        }
        free(val_str);

        add_step(exec, NODE_DECL_STMT, node->line, node->column, desc);
        return runtime_value_undefined();
    }

    case NODE_ASSIGN_STMT: {
        RuntimeValue val = evaluate_expr(exec, node->data.assign_stmt.expression);

        /* try to coerce to existing variable's type */
        RuntimeVar* existing = find_var(exec, node->data.assign_stmt.identifier);
        if (existing) {
            val = coerce_to_type(val, existing->value.type == RT_FLOAT ? TOKEN_KEYWORD_FLOAT :
                                      existing->value.type == RT_CHAR  ? TOKEN_KEYWORD_CHAR :
                                      TOKEN_KEYWORD_INT);
        }

        set_var(exec, node->data.assign_stmt.identifier, val);

        char* val_str = runtime_value_to_string(val);
        char desc[256];
        snprintf(desc, sizeof(desc), "%s = %s",
                 node->data.assign_stmt.identifier, val_str);
        free(val_str);

        add_step(exec, NODE_ASSIGN_STMT, node->line, node->column, desc);
        return val;
    }

    case NODE_IF_STMT: {
        RuntimeValue cond = evaluate_expr(exec, node->data.if_stmt.condition);
        int truthy = runtime_value_is_truthy(cond);
        free_runtime_value(&cond);

        char desc[256];
        if (truthy) {
            snprintf(desc, sizeof(desc), "if -> then branch");
        } else if (node->data.if_stmt.else_branch) {
            snprintf(desc, sizeof(desc), "if -> else branch");
        } else {
            snprintf(desc, sizeof(desc), "if -> skip (condition false)");
        }
        add_step(exec, NODE_IF_STMT, node->line, node->column, desc);

        if (truthy) {
            enter_scope(exec);
            execute_stmt(exec, node->data.if_stmt.then_branch);
            exit_scope(exec);
        } else if (node->data.if_stmt.else_branch) {
            enter_scope(exec);
            execute_stmt(exec, node->data.if_stmt.else_branch);
            exit_scope(exec);
        }

        return runtime_value_undefined();
    }

    case NODE_WHILE_STMT: {
        int iterations = 0;
        while (1) {
            if (exec->step_count >= MAX_EXECUTION_STEPS) {
                add_error(exec, node->line, node->column,
                          "Execution step limit exceeded (%d steps)", MAX_EXECUTION_STEPS);
                break;
            }

            RuntimeValue cond = evaluate_expr(exec, node->data.while_stmt.condition);
            int truthy = runtime_value_is_truthy(cond);
            free_runtime_value(&cond);

            if (!truthy) {
                char desc[64];
                snprintf(desc, sizeof(desc), "while -> exit (condition false)");
                add_step(exec, NODE_WHILE_STMT, node->line, node->column, desc);
                break;
            }

            iterations++;
            char desc[64];
            snprintf(desc, sizeof(desc), "while -> iteration %d", iterations);
            add_step(exec, NODE_WHILE_STMT, node->line, node->column, desc);

            enter_scope(exec);
            exec->break_flag = 0;
            exec->continue_flag = 0;

            execute_stmt(exec, node->data.while_stmt.body);

            int should_break = exec->break_flag;
            exec->break_flag = 0;
            exec->continue_flag = 0;

            exit_scope(exec);

            if (should_break) {
                char bdesc[64];
                snprintf(bdesc, sizeof(bdesc), "while -> break at iteration %d", iterations);
                add_step(exec, NODE_WHILE_STMT, node->line, node->column, bdesc);
                break;
            }

            if (exec->return_flag) break;
        }
        return runtime_value_undefined();
    }

    case NODE_FOR_STMT: {
        enter_scope(exec);

        /* init */
        if (node->data.for_stmt.init) {
            execute_stmt(exec, node->data.for_stmt.init);
        }

        int iterations = 0;
        while (1) {
            if (exec->step_count >= MAX_EXECUTION_STEPS) {
                add_error(exec, node->line, node->column,
                          "Execution step limit exceeded (%d steps)", MAX_EXECUTION_STEPS);
                break;
            }

            /* condition */
            if (node->data.for_stmt.condition) {
                RuntimeValue cond = evaluate_expr(exec, node->data.for_stmt.condition);
                int truthy = runtime_value_is_truthy(cond);
                free_runtime_value(&cond);

                if (!truthy) {
                    char desc[64];
                    snprintf(desc, sizeof(desc), "for -> exit (condition false)");
                    add_step(exec, NODE_FOR_STMT, node->line, node->column, desc);
                    break;
                }
            }

            iterations++;
            char desc[64];
            snprintf(desc, sizeof(desc), "for -> iteration %d", iterations);
            add_step(exec, NODE_FOR_STMT, node->line, node->column, desc);

            /* body */
            enter_scope(exec);
            exec->break_flag = 0;
            exec->continue_flag = 0;
            execute_stmt(exec, node->data.for_stmt.body);
            int should_break = exec->break_flag;
            exec->break_flag = 0;
            exec->continue_flag = 0;
            exit_scope(exec);

            if (should_break) {
                char bdesc[64];
                snprintf(bdesc, sizeof(bdesc), "for -> break at iteration %d", iterations);
                add_step(exec, NODE_FOR_STMT, node->line, node->column, bdesc);
                break;
            }

            if (exec->return_flag) break;

            /* update */
            if (node->data.for_stmt.update) {
                execute_stmt(exec, node->data.for_stmt.update);
            }
        }

        exit_scope(exec);
        return runtime_value_undefined();
    }

    case NODE_WRITE_STMT: {
        RuntimeValue val = evaluate_expr(exec, node->data.write_stmt.expression);
        char* val_str = runtime_value_to_string(val);

        /* format output based on type */
        char out_buf[256];
        switch (val.type) {
            case RT_INT:
                snprintf(out_buf, sizeof(out_buf), "%d\n", val.int_val);
                break;
            case RT_FLOAT:
                snprintf(out_buf, sizeof(out_buf), "%g\n", val.float_val);
                break;
            case RT_CHAR:
                snprintf(out_buf, sizeof(out_buf), "%c\n", val.char_val);
                break;
            case RT_STRING:
                snprintf(out_buf, sizeof(out_buf), "%s\n",
                         val.string_val ? val.string_val : "");
                break;
            default:
                snprintf(out_buf, sizeof(out_buf), "undefined\n");
                break;
        }
        append_output(exec, out_buf);

        char desc[256];
        snprintf(desc, sizeof(desc), "write %s", val_str);
        free(val_str);
        free_runtime_value(&val);

        add_step(exec, NODE_WRITE_STMT, node->line, node->column, desc);
        return runtime_value_undefined();
    }

    case NODE_READ_STMT: {
        const char* var_name = node->data.read_stmt.identifier;

        /* check if input is available */
        if (exec->input_pos >= exec->input_line_count) {
            add_error(exec, node->line, node->column,
                      "Read error: no more input available for variable '%s'", var_name);
            add_step(exec, NODE_READ_STMT, node->line, node->column, "read (no input)");
            return runtime_value_undefined();
        }

        const char* line = exec->input_lines[exec->input_pos++];

        /* determine the type of the existing variable */
        RuntimeVar* existing = find_var(exec, var_name);
        RuntimeValue val;

        if (existing) {
            /* parse input based on variable's current type */
            switch (existing->value.type) {
                case RT_INT: {
                    int ival = 0;
                    sscanf(line, "%d", &ival);
                    val = runtime_value_int(ival);
                    break;
                }
                case RT_FLOAT: {
                    double fval = 0.0;
                    sscanf(line, "%lf", &fval);
                    val = runtime_value_float(fval);
                    break;
                }
                case RT_CHAR: {
                    char cval = '\0';
                    if (line[0] != '\0') cval = line[0];
                    val = runtime_value_char(cval);
                    break;
                }
                default:
                    val = runtime_value_string(line);
                    break;
            }
            free_runtime_value(&existing->value);
            existing->value = copy_runtime_value(val);
        } else {
            /* variable not declared yet, store as string */
            val = runtime_value_string(line);
            declare_var(exec, var_name, val);
        }

        char desc[256];
        char* val_str = runtime_value_to_string(val);
        snprintf(desc, sizeof(desc), "read %s = %s", var_name, val_str);
        free(val_str);

        add_step(exec, NODE_READ_STMT, node->line, node->column, desc);
        return val;
    }

    case NODE_BREAK_STMT:
        exec->break_flag = 1;
        add_step(exec, NODE_BREAK_STMT, node->line, node->column, "break");
        return runtime_value_undefined();

    case NODE_CONTINUE_STMT:
        exec->continue_flag = 1;
        add_step(exec, NODE_CONTINUE_STMT, node->line, node->column, "continue");
        return runtime_value_undefined();

    case NODE_RETURN_STMT: {
        RuntimeValue val = runtime_value_undefined();
        if (node->data.return_stmt.expression) {
            val = evaluate_expr(exec, node->data.return_stmt.expression);
        }
        exec->return_flag = 1;
        free_runtime_value(&exec->return_value);
        exec->return_value = copy_runtime_value(val);

        char* val_str = runtime_value_to_string(val);
        char desc[256];
        snprintf(desc, sizeof(desc), "return %s", val_str);
        free(val_str);
        free_runtime_value(&val);

        add_step(exec, NODE_RETURN_STMT, node->line, node->column, desc);
        return runtime_value_undefined();
    }

    default:
        return runtime_value_undefined();
    }
}

/* ============================================================
 * Input buffer parsing
 * ============================================================ */

static void parse_input_buffer(Executor* exec, const char* input) {
    if (!input || input[0] == '\0') {
        exec->input_lines = NULL;
        exec->input_line_count = 0;
        exec->input_pos = 0;
        return;
    }

    /* count lines first */
    int count = 1;
    for (const char* p = input; *p; p++) {
        if (*p == '\n') count++;
    }

    exec->input_lines = (char**)safe_malloc(sizeof(char*) * count);
    exec->input_line_count = 0;
    exec->input_pos = 0;

    const char* start = input;
    for (const char* p = input; ; p++) {
        if (*p == '\n' || *p == '\0') {
            size_t len = (size_t)(p - start);
            /* trim trailing \r */
            if (len > 0 && start[len - 1] == '\r') len--;
            char* line = (char*)safe_malloc(len + 1);
            memcpy(line, start, len);
            line[len] = '\0';
            exec->input_lines[exec->input_line_count++] = line;
            if (*p == '\0') break;
            start = p + 1;
        }
    }
}

/* ============================================================
 * Public API
 * ============================================================ */

ExecutionResult* execute_program(ASTNode* root) {
    return execute_program_with_input(root, NULL);
}

ExecutionResult* execute_program_with_input(ASTNode* root, const char* input) {
    if (!root) {
        ExecutionResult* result = (ExecutionResult*)safe_malloc(sizeof(ExecutionResult));
        memset(result, 0, sizeof(ExecutionResult));
        result->success = 0;
        result->output = safe_strdup("");
        result->errors = (RuntimeErrorInfo*)safe_malloc(sizeof(RuntimeErrorInfo));
        result->errors->line = 0;
        result->errors->column = 0;
        result->errors->message = safe_strdup("No AST to execute");
        result->errors->next = NULL;
        result->error_count = 1;
        return result;
    }

    Executor* exec = executor_create();
    parse_input_buffer(exec, input);
    execute_stmt(exec, root);

    /* build result */
    ExecutionResult* result = (ExecutionResult*)safe_malloc(sizeof(ExecutionResult));
    result->success = (exec->error_count == 0);
    result->output = safe_strdup(exec->output);
    result->steps = exec->steps_head;
    result->step_count = exec->step_count;
    result->errors = exec->errors;
    result->error_count = exec->error_count;
    result->return_value = copy_runtime_value(exec->return_value);

    /* detach data from executor so we don't free it twice */
    exec->steps_head = NULL;
    exec->steps_tail = NULL;
    exec->errors = NULL;

    executor_destroy(exec);
    return result;
}

void execution_result_destroy(ExecutionResult* result) {
    if (!result) return;

    free(result->output);

    ExecutionStep* step = result->steps;
    while (step) {
        ExecutionStep* next = step->next;
        free(step->description);
        free(step->output_delta);
        free_runtime_var_list(step->variables);
        free(step);
        step = next;
    }

    RuntimeErrorInfo* err = result->errors;
    while (err) {
        RuntimeErrorInfo* next = err->next;
        free(err->message);
        free(err);
        err = next;
    }

    free_runtime_value(&result->return_value);
    free(result);
}

/* ============================================================
 * JSON serialization
 * ============================================================ */

static void json_append_variables(JsonBuffer* jb, RuntimeVar* vars) {
    jb_append(jb, "[");
    RuntimeVar* v = vars;
    int first = 1;
    while (v) {
        if (!first) jb_append(jb, ",");
        first = 0;

        jb_appendf(jb, "{\"name\":\"");
        json_escape_append(jb, v->name);
        jb_append(jb, "\",\"type\":\"");
        jb_append(jb, runtime_type_to_string(v->value.type));
        jb_append(jb, "\",\"value\":");

        switch (v->value.type) {
            case RT_INT:
                jb_appendf(jb, "%d", v->value.int_val);
                break;
            case RT_FLOAT:
                jb_appendf(jb, "%g", v->value.float_val);
                break;
            case RT_CHAR:
                jb_appendf(jb, "\"%c\"", v->value.char_val);
                break;
            case RT_STRING:
                jb_append(jb, "\"");
                json_escape_append(jb, v->value.string_val ? v->value.string_val : "");
                jb_append(jb, "\"");
                break;
            case RT_VOID:
                jb_append(jb, "\"void\"");
                break;
            case RT_UNDEFINED:
            default:
                jb_append(jb, "\"undefined\"");
                break;
        }
        jb_append(jb, "}");
        v = v->next;
    }
    jb_append(jb, "]");
}

char* execution_result_to_json(ExecutionResult* result) {
    if (!result) return safe_strdup("{\"success\":false,\"error\":\"null result\"}");

    JsonBuffer* jb = jb_create();

    jb_appendf(jb, "{\"success\":%s", result->success ? "true" : "false");

    /* output */
    jb_append(jb, ",\"output\":\"");
    json_escape_append(jb, result->output ? result->output : "");
    jb_append(jb, "\"");

    /* step count */
    jb_appendf(jb, ",\"step_count\":%d", result->step_count);

    /* steps */
    jb_append(jb, ",\"steps\":[");
    ExecutionStep* step = result->steps;
    int first = 1;
    while (step) {
        if (!first) jb_append(jb, ",");
        first = 0;

        jb_appendf(jb, "{\"step\":%d", step->step_number);
        jb_appendf(jb, ",\"node_type\":\"%s\"", node_type_to_string(step->node_type));
        jb_appendf(jb, ",\"line\":%d", step->line);
        jb_appendf(jb, ",\"column\":%d", step->column);
        jb_append(jb, ",\"description\":\"");
        json_escape_append(jb, step->description);
        jb_append(jb, "\"");
        jb_append(jb, ",\"output\":\"");
        json_escape_append(jb, step->output_delta ? step->output_delta : "");
        jb_append(jb, "\"");
        jb_append(jb, ",\"variables\":");
        json_append_variables(jb, step->variables);
        jb_append(jb, "}");

        step = step->next;
    }
    jb_append(jb, "]");

    /* errors */
    jb_append(jb, ",\"errors\":[");
    RuntimeErrorInfo* err = result->errors;
    first = 1;
    while (err) {
        if (!first) jb_append(jb, ",");
        first = 0;

        jb_appendf(jb, "{\"line\":%d,\"column\":%d,\"message\":\"", err->line, err->column);
        json_escape_append(jb, err->message);
        jb_append(jb, "\"}");

        err = err->next;
    }
    jb_append(jb, "]");

    /* return value */
    jb_append(jb, ",\"return_value\":{\"type\":\"");
    jb_append(jb, runtime_type_to_string(result->return_value.type));
    jb_append(jb, "\",\"value\":");
    switch (result->return_value.type) {
        case RT_INT:
            jb_appendf(jb, "%d", result->return_value.int_val);
            break;
        case RT_FLOAT:
            jb_appendf(jb, "%g", result->return_value.float_val);
            break;
        case RT_CHAR:
            jb_appendf(jb, "\"%c\"", result->return_value.char_val);
            break;
        case RT_STRING:
            jb_append(jb, "\"");
            json_escape_append(jb, result->return_value.string_val ? result->return_value.string_val : "");
            jb_append(jb, "\"");
            break;
        default:
            jb_append(jb, "\"undefined\"");
            break;
    }
    jb_append(jb, "}");

    jb_append(jb, "}");

    return jb_finish(jb);
}

/* ============================================================
 * Human-readable print
 * ============================================================ */

void execution_result_print(ExecutionResult* result) {
    if (!result) {
        printf("No execution result.\n");
        return;
    }

    printf("=== Execution Results ===\n");
    printf("Success: %s\n", result->success ? "Yes" : "No");

    if (result->output && result->output[0]) {
        printf("\n--- Output ---\n");
        printf("%s", result->output);
    }

    if (result->step_count > 0) {
        printf("\n--- Execution Trace (%d steps) ---\n", result->step_count);
        ExecutionStep* step = result->steps;
        while (step) {
            printf("  [%d] %s (line %d, col %d): %s\n",
                   step->step_number,
                   node_type_to_string(step->node_type),
                   step->line, step->column,
                   step->description);

            if (step->variables) {
                printf("       Variables: ");
                RuntimeVar* v = step->variables;
                int first = 1;
                while (v) {
                    if (!first) printf(", ");
                    first = 0;
                    char* val_str = runtime_value_to_string(v->value);
                    printf("%s=%s", v->name, val_str);
                    free(val_str);
                    v = v->next;
                }
                printf("\n");
            }

            step = step->next;
        }
    }

    if (result->error_count > 0) {
        printf("\n--- Runtime Errors (%d) ---\n", result->error_count);
        RuntimeErrorInfo* err = result->errors;
        while (err) {
            printf("  [%d:%d] %s\n", err->line, err->column, err->message);
            err = err->next;
        }
    }
}
