#ifndef EXECUTOR_H
#define EXECUTOR_H

#include "ast.h"
#include "token.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MAX_EXECUTION_STEPS 10000

/* Runtime value types */
typedef enum {
    RT_INT = 0,
    RT_FLOAT,
    RT_CHAR,
    RT_STRING,
    RT_VOID,
    RT_UNDEFINED
} RuntimeType;

typedef struct {
    RuntimeType type;
    union {
        int int_val;
        double float_val;
        char char_val;
        char* string_val;
    };
} RuntimeValue;

/* Runtime variable */
typedef struct RuntimeVar {
    char* name;
    RuntimeValue value;
    struct RuntimeVar* next;
} RuntimeVar;

/* Execution step for trace */
typedef struct ExecutionStep {
    int step_number;
    NodeType node_type;
    int line;
    int column;
    char* description;
    char* output_delta;
    RuntimeVar* variables;
    struct ExecutionStep* next;
} ExecutionStep;

/* Runtime error */
typedef struct RuntimeErrorInfo {
    int line;
    int column;
    char* message;
    struct RuntimeErrorInfo* next;
} RuntimeErrorInfo;

/* Execution result */
typedef struct ExecutionResult {
    int success;
    char* output;
    ExecutionStep* steps;
    int step_count;
    RuntimeErrorInfo* errors;
    int error_count;
    RuntimeValue return_value;
} ExecutionResult;

/* Main API */
ExecutionResult* execute_program(ASTNode* root);
ExecutionResult* execute_program_with_input(ASTNode* root, const char* input);
void execution_result_destroy(ExecutionResult* result);
char* execution_result_to_json(ExecutionResult* result);
void execution_result_print(ExecutionResult* result);

/* Utility */
const char* runtime_type_to_string(RuntimeType type);
RuntimeValue runtime_value_undefined(void);
RuntimeValue runtime_value_int(int val);
RuntimeValue runtime_value_float(double val);
RuntimeValue runtime_value_char(char val);
RuntimeValue runtime_value_string(const char* val);
int runtime_value_is_truthy(RuntimeValue val);

#ifdef __cplusplus
}
#endif

#endif
