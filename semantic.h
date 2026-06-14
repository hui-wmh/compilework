#ifndef SEMANTIC_H
#define SEMANTIC_H

#include "ast.h"
#include "symtab.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SEM_ERROR_REDECLARED = 1,
    SEM_ERROR_UNDEFINED,
    SEM_ERROR_UNINITIALIZED,
    SEM_ERROR_TYPE_MISMATCH,
    SEM_ERROR_INVALID_OPERAND,
    SEM_ERROR_INVALID_CONDITION,
    SEM_ERROR_INVALID_BREAK,
    SEM_ERROR_INVALID_CONTINUE,
    SEM_ERROR_INVALID_DECLARATION,
    SEM_WARNING_IMPLICIT_DECLARATION
} SemanticErrorType;

typedef enum {
    SEM_SEVERITY_ERROR = 0,
    SEM_SEVERITY_WARNING = 1
} SemanticSeverity;

typedef struct SemanticError {
    SemanticErrorType type;
    SemanticSeverity severity;
    int line;
    int column;
    char* name;
    char* message;
    struct SemanticError* next;
} SemanticError;

typedef struct SemanticResult {
    SymbolTable* symbols;
    SemanticError* errors;
    int error_count;
    int warning_count;
    int ok;
} SemanticResult;

SemanticResult* semantic_analyze(ASTNode* root);
void semantic_result_destroy(SemanticResult* result);
char* semantic_result_to_json(SemanticResult* result);
char* semantic_errors_to_json(SemanticResult* result);
void semantic_print_result(SemanticResult* result);

const char* semantic_error_type_to_string(SemanticErrorType type);
const char* semantic_severity_to_string(SemanticSeverity severity);

#ifdef __cplusplus
}
#endif

#endif
