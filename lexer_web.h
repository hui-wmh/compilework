#ifndef LEXER_WEB_H
#define LEXER_WEB_H

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#else
#define EMSCRIPTEN_KEEPALIVE
#endif

#include "token.h"

// 返回 JSON 格式的 Token 分析结果
// 调用时机：用户点击"词法分析"按钮或点击"执行"时被调用
EMSCRIPTEN_KEEPALIVE
char* analyze_tokens(const char* source_code);

// 释放返回的 JSON 字符串内存
EMSCRIPTEN_KEEPALIVE
void free_json_result(char* result);

#endif
