# matum compiler Makefile
# Supports Windows (MinGW/MSYS2), macOS, Linux
# Build output goes to build/ directory

CC = gcc
CFLAGS = -Wall -Wextra -std=c99 -g
TARGET = matumc
SRCDIR = src
BUILDDIR = build

SRCS = $(SRCDIR)/main.c \
       $(SRCDIR)/tokens.c \
       $(SRCDIR)/lexer.c \
       $(SRCDIR)/ast.c \
       $(SRCDIR)/parser.c \
       $(SRCDIR)/codegen.c \
       $(SRCDIR)/utils.c

ifeq ($(OS),Windows_NT)
    SRCS += $(SRCDIR)/platform/windows/win_masm.c \
            $(SRCDIR)/platform/windows/platform_win.c
    TARGET_EXT = .exe
else
    SRCS += $(SRCDIR)/platform/linux/linux_asm.c \
            $(SRCDIR)/platform/linux/platform_linux.c
    TARGET_EXT =
endif

OBJS = $(patsubst $(SRCDIR)/%.c,$(BUILDDIR)/%.o,$(SRCS))

.PHONY: all clean test

all: $(BUILDDIR)/$(TARGET)$(TARGET_EXT)

$(BUILDDIR)/$(TARGET)$(TARGET_EXT): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^

$(BUILDDIR)/%.o: $(SRCDIR)/%.c | $(BUILDDIR)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -I$(SRCDIR)/platform -I$(SRCDIR)/platform/windows -I$(SRCDIR)/platform/linux -c -o $@ $<

$(BUILDDIR):
	mkdir -p $(BUILDDIR)

clean:
	rm -rf $(BUILDDIR)

test: $(BUILDDIR)/$(TARGET)$(TARGET_EXT)
	./$(BUILDDIR)/$(TARGET)$(TARGET_EXT) examples/hello.mtm -o build/hello$(TARGET_EXT)
	./build/hello$(TARGET_EXT)
