#ifndef COMMON_H
#define COMMON_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdbool.h>

#include "token.h"

#define ERROR_OUTPUT_FORMAT "[%s:%d:%d] Error %d: %s\n"

void error_report(ErrorCode code, const char* file, int line, int column, const char* message);
const char* get_error_message(ErrorCode code);

static inline void* safe_malloc(size_t size) {
    void* ptr = malloc(size == 0 ? 1 : size);
    if (ptr == NULL) {
        fprintf(stderr, "Fatal error: Memory allocation failed\n");
        exit(EXIT_FAILURE);
    }
    return ptr;
}

static inline void* safe_realloc(void* ptr, size_t size) {
    void* new_ptr = realloc(ptr, size == 0 ? 1 : size);
    if (new_ptr == NULL) {
        fprintf(stderr, "Fatal error: Memory reallocation failed\n");
        exit(EXIT_FAILURE);
    }
    return new_ptr;
}

/*
 * C99 标准库里不保证有 strdup，Windows / Linux 的编译表现也不完全一致。
 * 这里手写一个安全版本，避免在 gcc -std=c99 下出现 implicit declaration 报错。
 */
static inline char* safe_strdup(const char* str) {
    if (str == NULL) return NULL;
    size_t len = strlen(str);
    char* dup = (char*)safe_malloc(len + 1);
    memcpy(dup, str, len + 1);
    return dup;
}

/* 兼容原 lexer.c 中直接调用 strdup 的写法。 */
#ifndef strdup
#define strdup safe_strdup
#endif

#endif
