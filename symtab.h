#ifndef SYMTAB_H
#define SYMTAB_H

#include "token.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SYM_TYPE_UNKNOWN = 0,
    SYM_TYPE_INT,
    SYM_TYPE_FLOAT,
    SYM_TYPE_CHAR,
    SYM_TYPE_STRING,
    SYM_TYPE_VOID,
    SYM_TYPE_BOOL,
    SYM_TYPE_ERROR
} SymbolType;

typedef enum {
    SYM_KIND_VARIABLE = 0,
    SYM_KIND_FUNCTION,
    SYM_KIND_TEMP
} SymbolKind;

typedef struct Symbol {
    char* name;
    SymbolType type;
    SymbolKind kind;
    int scope_id;
    int scope_level;
    int line;
    int column;
    int initialized;
    int is_implicit;
    char* origin;
    struct Symbol* next;
} Symbol;

typedef struct Scope {
    int id;
    int level;
    struct Scope* parent;
    Symbol* symbols;
    struct Scope* created_next;
} Scope;

typedef struct SymbolTable {
    Scope* root;
    Scope* current;
    Scope* all_scopes;
    int next_scope_id;
} SymbolTable;

SymbolTable* symtab_create(void);
void symtab_destroy(SymbolTable* table);
Scope* symtab_enter_scope(SymbolTable* table);
void symtab_exit_scope(SymbolTable* table);

Symbol* symtab_declare(SymbolTable* table,
                       const char* name,
                       SymbolType type,
                       SymbolKind kind,
                       int line,
                       int column,
                       int initialized,
                       int is_implicit,
                       const char* origin);

Symbol* symtab_lookup_current(SymbolTable* table, const char* name);
Symbol* symtab_lookup(SymbolTable* table, const char* name);

const char* symbol_type_to_string(SymbolType type);
const char* symbol_kind_to_string(SymbolKind kind);
SymbolType symbol_type_from_token(TokenType token_type);
int symbol_type_is_numeric(SymbolType type);
int symbol_type_can_assign(SymbolType lhs, SymbolType rhs);

char* symtab_to_json(SymbolTable* table);
void symtab_print(SymbolTable* table);

#ifdef __cplusplus
}
#endif

#endif
