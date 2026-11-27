# Makefile - Knight Maze : La Descente

CC      ?= gcc
CFLAGS  ?= -std=c17 -Wall -Wextra -O2 -g
CFLAGS  += -Isrc -Iinclude
LDFLAGS ?=

SRC  := $(wildcard src/*.c)
OBJ  := $(SRC:src/%.c=build/%.o)
DEP  := $(OBJ:.o=.d)
BIN  := build/game

UNAME_S := $(shell uname -s)

# macOS (Homebrew + pkg-config)
ifeq ($(UNAME_S),Darwin)
    CFLAGS  += $(shell pkg-config --cflags raylib)
    LDFLAGS += $(shell pkg-config --libs raylib)
endif

# Linux
ifeq ($(UNAME_S),Linux)
    CFLAGS  += $(shell pkg-config --cflags raylib)
    LDFLAGS += $(shell pkg-config --libs raylib) -lm
endif

# Windows (MSYS2 / MinGW64)
ifeq ($(OS),Windows_NT)
    CFLAGS  += $(shell pkg-config --cflags raylib)
    LDFLAGS += $(shell pkg-config --libs raylib)
endif

all: $(BIN)

$(BIN): $(OBJ)
	$(CC) $(OBJ) -o $@ $(LDFLAGS)

build/%.o: src/%.c
	@mkdir -p build
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

run: $(BIN)
	./$(BIN)

# test de la génération procédurale (sans fenêtre)
TEST_OBJ := $(filter-out build/main.o,$(OBJ))
build/gen_check: tests/gen_check.c $(TEST_OBJ)
	$(CC) $(CFLAGS) tests/gen_check.c $(TEST_OBJ) -o $@ $(LDFLAGS)

test: build/gen_check
	./build/gen_check

clean:
	rm -rf build

-include $(DEP)

.PHONY: all run test clean
