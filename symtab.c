#include "symtab.h"
#include "common.h"
#include <stdarg.h>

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

static Scope* scope_create(SymbolTable* table, Scope* parent) {
    Scope* scope = (Scope*)safe_malloc(sizeof(Scope));
    scope->id = table->next_scope_id++;
    scope->level = parent ? parent->level + 1 : 0;
    scope->parent = parent;
    scope->symbols = NULL;
    scope->created_next = NULL;

    if (!table->all_scopes) {
        table->all_scopes = scope;
    } else {
        Scope* p = table->all_scopes;
        while (p->created_next) p = p->created_next;
        p->created_next = scope;
    }
    return scope;
}

SymbolTable* symtab_create(void) {
    SymbolTable* table = (SymbolTable*)safe_malloc(sizeof(SymbolTable));
    table->root = NULL;
    table->current = NULL;
    table->all_scopes = NULL;
    table->next_scope_id = 0;
    table->root = scope_create(table, NULL);
    table->current = table->root;
    return table;
}

void symtab_destroy(SymbolTable* table) {
    if (!table) return;
    Scope* scope = table->all_scopes;
    while (scope) {
        Scope* next_scope = scope->created_next;
        Symbol* sym = scope->symbols;
        while (sym) {
            Symbol* next_sym = sym->next;
            free(sym->name);
            free(sym->origin);
            free(sym);
            sym = next_sym;
        }
        free(scope);
        scope = next_scope;
    }
    free(table);
}

Scope* symtab_enter_scope(SymbolTable* table) {
    if (!table) return NULL;
    Scope* scope = scope_create(table, table->current);
    table->current = scope;
    return scope;
}

void symtab_exit_scope(SymbolTable* table) {
    if (!table || !table->current) return;
    if (table->current->parent) {
        table->current = table->current->parent;
    }
}

Symbol* symtab_lookup_current(SymbolTable* table, const char* name) {
    if (!table || !table->current || !name) return NULL;
    Symbol* sym = table->current->symbols;
    while (sym) {
        if (strcmp(sym->name, name) == 0) return sym;
        sym = sym->next;
    }
    return NULL;
}

Symbol* symtab_lookup(SymbolTable* table, const char* name) {
    if (!table || !name) return NULL;
    Scope* scope = table->current;
    while (scope) {
        Symbol* sym = scope->symbols;
        while (sym) {
            if (strcmp(sym->name, name) == 0) return sym;
            sym = sym->next;
        }
        scope = scope->parent;
    }
    return NULL;
}

Symbol* symtab_declare(SymbolTable* table,
                       const char* name,
                       SymbolType type,
                       SymbolKind kind,
                       int line,
                       int column,
                       int initialized,
                       int is_implicit,
                       const char* origin) {
    if (!table || !table->current || !name) return NULL;
    if (symtab_lookup_current(table, name)) return NULL;

    Symbol* sym = (Symbol*)safe_malloc(sizeof(Symbol));
    sym->name = safe_strdup(name);
    sym->type = type;
    sym->kind = kind;
    sym->scope_id = table->current->id;
    sym->scope_level = table->current->level;
    sym->line = line;
    sym->column = column;
    sym->initialized = initialized;
    sym->is_implicit = is_implicit;
    sym->origin = safe_strdup(origin ? origin : "explicit");
    sym->next = table->current->symbols;
    table->current->symbols = sym;
    return sym;
}

const char* symbol_type_to_string(SymbolType type) {
    switch (type) {
        case SYM_TYPE_INT: return "int";
        case SYM_TYPE_FLOAT: return "float";
        case SYM_TYPE_CHAR: return "char";
        case SYM_TYPE_STRING: return "string";
        case SYM_TYPE_VOID: return "void";
        case SYM_TYPE_BOOL: return "bool";
        case SYM_TYPE_ERROR: return "error";
        case SYM_TYPE_UNKNOWN:
        default: return "unknown";
    }
}

const char* symbol_kind_to_string(SymbolKind kind) {
    switch (kind) {
        case SYM_KIND_VARIABLE: return "variable";
        case SYM_KIND_FUNCTION: return "function";
        case SYM_KIND_TEMP: return "temp";
        default: return "unknown";
    }
}

SymbolType symbol_type_from_token(TokenType token_type) {
    switch (token_type) {
        case TOKEN_KEYWORD_INT: return SYM_TYPE_INT;
        case TOKEN_KEYWORD_FLOAT: return SYM_TYPE_FLOAT;
        case TOKEN_KEYWORD_CHAR: return SYM_TYPE_CHAR;
        case TOKEN_KEYWORD_VOID: return SYM_TYPE_VOID;
        case TOKEN_INTEGER: return SYM_TYPE_INT;
        case TOKEN_FLOAT: return SYM_TYPE_FLOAT;
        case TOKEN_CHAR: return SYM_TYPE_CHAR;
        case TOKEN_STRING: return SYM_TYPE_STRING;
        default: return SYM_TYPE_UNKNOWN;
    }
}

int symbol_type_is_numeric(SymbolType type) {
    return type == SYM_TYPE_INT || type == SYM_TYPE_FLOAT || type == SYM_TYPE_CHAR || type == SYM_TYPE_BOOL;
}

int symbol_type_can_assign(SymbolType lhs, SymbolType rhs) {
    if (lhs == SYM_TYPE_ERROR || rhs == SYM_TYPE_ERROR || rhs == SYM_TYPE_UNKNOWN) return 1;
    if (lhs == rhs) return 1;
    if (lhs == SYM_TYPE_FLOAT && (rhs == SYM_TYPE_INT || rhs == SYM_TYPE_CHAR || rhs == SYM_TYPE_BOOL)) return 1;
    if (lhs == SYM_TYPE_INT && (rhs == SYM_TYPE_CHAR || rhs == SYM_TYPE_BOOL)) return 1;
    if (lhs == SYM_TYPE_CHAR && rhs == SYM_TYPE_INT) return 1; /* 允许窄化，语义结果中不作为错误 */
    return 0;
}

char* symtab_to_json(SymbolTable* table) {
    JsonBuffer* jb = jb_create();
    jb_append(jb, "{\"scopes\":[");
    int first_scope = 1;
    for (Scope* scope = table ? table->all_scopes : NULL; scope; scope = scope->created_next) {
        if (!first_scope) jb_append(jb, ",");
        first_scope = 0;
        jb_appendf(jb, "{\"id\":%d,\"level\":%d,\"parent\":", scope->id, scope->level);
        if (scope->parent) jb_appendf(jb, "%d", scope->parent->id);
        else jb_append(jb, "null");
        jb_append(jb, ",\"symbols\":[");
        int first_sym = 1;
        for (Symbol* sym = scope->symbols; sym; sym = sym->next) {
            if (!first_sym) jb_append(jb, ",");
            first_sym = 0;
            jb_append(jb, "{");
            jb_append(jb, "\"name\":\""); json_escape_append(jb, sym->name); jb_append(jb, "\",");
            jb_appendf(jb, "\"type\":\"%s\",\"kind\":\"%s\",", symbol_type_to_string(sym->type), symbol_kind_to_string(sym->kind));
            jb_appendf(jb, "\"scope_id\":%d,\"scope_level\":%d,", sym->scope_id, sym->scope_level);
            jb_appendf(jb, "\"line\":%d,\"column\":%d,", sym->line, sym->column);
            jb_appendf(jb, "\"initialized\":%s,\"implicit\":%s,", sym->initialized ? "true" : "false", sym->is_implicit ? "true" : "false");
            jb_append(jb, "\"origin\":\""); json_escape_append(jb, sym->origin); jb_append(jb, "\"");
            jb_append(jb, "}");
        }
        jb_append(jb, "]}");
    }
    jb_append(jb, "]}");
    return jb_finish(jb);
}

void symtab_print(SymbolTable* table) {
    char* json = symtab_to_json(table);
    printf("%s\n", json);
    free(json);
}
