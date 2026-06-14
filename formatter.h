#ifndef FORMATTER_H
#define FORMATTER_H

#include "ast.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Format AST back into nicely indented C source code.
 * Returns a malloc'd string; caller must free it. */
char* format_ast(ASTNode* root);

/* Format AST and output as JSON: {"formatted": "..."} */
char* format_ast_to_json(ASTNode* root);

#ifdef __cplusplus
}
#endif

#endif
