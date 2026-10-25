# matum compiler Makefile
# Supports Windows (MinGW/MSYS2), macOS, Linux

CC = gcc
CFLAGS = -Wall -Wextra -std=c99 -g
TARGET = matumc
SRCDIR = src

SRCS = $(SRCDIR)/main.c \
       $(SRCDIR)/tokens.c \
       $(SRCDIR)/lexer.c \
       $(SRCDIR)/ast.c \
       $(SRCDIR)/parser.c \
       $(SRCDIR)/codegen.c \
       $(SRCDIR)/utils.c \
       $(SRCDIR)/win_masm.c

OBJS = $(SRCS:.c=.o)

# Windows executable extension
ifeq ($(OS),Windows_NT)
    TARGET_EXT = .exe
    RM = del /Q
else
    TARGET_EXT =
    RM = rm -f
endif

.PHONY: all clean test run-test

all: $(TARGET)$(TARGET_EXT)

$(TARGET)$(TARGET_EXT): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^

$(SRCDIR)/%.o: $(SRCDIR)/%.c
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	$(RM) $(SRCDIR)/*.o $(TARGET)$(TARGET_EXT) examples/*.s examples/*.exe a.out matum_out.exe

# 编译并运行示例
test: $(TARGET)$(TARGET_EXT)
	./$(TARGET)$(TARGET_EXT) examples/hello.mtm -o examples/hello$(TARGET_EXT)
	./examples/hello$(TARGET_EXT)

# 只生成汇编代码
gen-asm: $(TARGET)$(TARGET_EXT)
	./$(TARGET)$(TARGET_EXT) -S examples/hello.mtm

# 查看 tokens
tokens: $(TARGET)$(TARGET_EXT)
	./$(TARGET)$(TARGET_EXT) --tokens examples/hello.mtm

# 查看 AST
ast: $(TARGET)$(TARGET_EXT)
	./$(TARGET)$(TARGET_EXT) --ast examples/hello.mtm

# 自举测试：编译 bootstrap_test.mtm 并运行
test-bootstrap: $(TARGET)$(TARGET_EXT)
	./$(TARGET)$(TARGET_EXT) tests/bootstrap_test.mtm -o tests/bootstrap_test$(TARGET_EXT)
	./tests/bootstrap_test$(TARGET_EXT)
