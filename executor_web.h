#ifndef EXECUTOR_WEB_H
#define EXECUTOR_WEB_H

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#else
#define EMSCRIPTEN_KEEPALIVE
#endif

#include "token.h"

/* Execute source code and return JSON result.
 * JSON includes: execution trace, variable states, output, errors.
 * Caller must free the returned string with free_execute_json(). */
EMSCRIPTEN_KEEPALIVE
char* execute_source(const char* source_code);

/* Execute source code with input buffer for read statements.
 * Input is a newline-separated string, each line consumed by one read.
 * Caller must free the returned string with free_execute_json(). */
EMSCRIPTEN_KEEPALIVE
char* execute_source_with_input(const char* source_code, const char* input);

/* Free the JSON string returned by execute_source */
EMSCRIPTEN_KEEPALIVE
void free_execute_json(char* result);

/* Format source code and return JSON result: {"formatted": "..."}.
 * Caller must free the returned string with free_format_json(). */
EMSCRIPTEN_KEEPALIVE
char* format_source(const char* source_code);

/* Free the JSON string returned by format_source */
EMSCRIPTEN_KEEPALIVE
void free_format_json(char* result);

#endif
