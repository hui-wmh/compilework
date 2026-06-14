CC = gcc
CFLAGS = -Wall -Wextra -std=c99 -g

SRCS = main.c lexer.c ast.c parser.c symtab.c semantic.c
OBJS = $(SRCS:.c=.o)
TARGET = compiler

# Web 接口版本：A 同学/E 同学如果只需要词法 JSON，可继续使用这个目标
WEB_SRCS = lexer.c lexer_web.c parser.c ast.c semantic.c symtab.c executor.c executor_web.c formatter.c
WEB_OBJS = $(WEB_SRCS:.c=.o)
WEB_TARGET = lexer_web

# Emscripten 编译（需要安装 Emscripten,需改为自己的环境路径）
EMSCRIPTEN_CC = D:/BUCT/compilework/compilework/emsdk/upstream/emscripten/emcc
EMSCRIPTEN_CFLAGS = -Wall -Wextra -std=c99 -O2 -s ALLOW_MEMORY_GROWTH=1 -s INITIAL_MEMORY=16777216
EMSCRIPTEN_TARGET = lexer_web.js

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^

# 编译 Web 接口静态库
$(WEB_TARGET): $(WEB_OBJS)
	ar rcs liblexer_web.a lexer.o lexer_web.o

# Emscripten 编译（生成 JavaScript 模块）
web:
	$(EMSCRIPTEN_CC) $(EMSCRIPTEN_CFLAGS) -s EXPORTED_FUNCTIONS='["_analyze_tokens", "_analyze_syntax", "_analyze_semantic", "_analyze_full", "_free_json_result", "_execute_source", "_execute_source_with_input", "_free_execute_json", "_format_source", "_free_format_json"]' -s EXPORTED_RUNTIME_METHODS='["ccall", "cwrap", "UTF8ToString"]' -o $(EMSCRIPTEN_TARGET) $(WEB_SRCS)

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f $(OBJS) $(TARGET) $(WEB_OBJS) $(WEB_TARGET) liblexer_web.a $(EMSCRIPTEN_TARGET)

.PHONY: all clean web
