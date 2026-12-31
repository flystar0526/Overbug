CC ?= gcc
CLANG_FORMAT ?= clang-format
UV ?= uv

BUILD_DIR := build
SERVER_BIN := $(BUILD_DIR)/overbug-server
TEST_C_BIN := $(BUILD_DIR)/test_c

CFLAGS := -std=c11 -Wall -Wextra -Werror -O2 -MMD -MP -D_GNU_SOURCE -Iinclude -Iserver/include
LDFLAGS := -lpthread -lm

SERVER_LIB_SRCS := $(filter-out server/src/main.c,$(wildcard server/src/*.c))
SERVER_MAIN_SRC := server/src/main.c
TEST_C_SRCS := $(wildcard tests/c/*.c)

SERVER_LIB_OBJS := $(patsubst server/src/%.c,$(BUILD_DIR)/server/%.o,$(SERVER_LIB_SRCS))
SERVER_MAIN_OBJ := $(BUILD_DIR)/server/main.o
TEST_C_OBJS := $(patsubst tests/c/%.c,$(BUILD_DIR)/tests/%.o,$(TEST_C_SRCS))
DEPS := $(SERVER_LIB_OBJS:.o=.d) $(SERVER_MAIN_OBJ:.o=.d) $(TEST_C_OBJS:.o=.d)

C_FORMAT_FILES := $(wildcard include/overbug/*.h server/include/overbug/*.h server/src/*.c \
	tests/c/*.h tests/c/*.c reader/include/*.h reader/src/*.c driver/*.c)

.PHONY: all build test test-c test-py format check check-c check-py clean

all: build

build: $(SERVER_BIN)

$(SERVER_BIN): $(SERVER_LIB_OBJS) $(SERVER_MAIN_OBJ)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

$(TEST_C_BIN): $(SERVER_LIB_OBJS) $(TEST_C_OBJS)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

$(BUILD_DIR)/server/%.o: server/src/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c -o $@ $<

$(BUILD_DIR)/tests/%.o: tests/c/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c -o $@ $<

test: test-c test-py

test-c: $(TEST_C_BIN)
	./$(TEST_C_BIN)

test-py: $(SERVER_BIN)
	OVERBUG_SERVER_BIN=$(CURDIR)/$(SERVER_BIN) $(UV) run --project client pytest tests/python

format:
	@if [ -n "$(C_FORMAT_FILES)" ]; then $(CLANG_FORMAT) -i $(C_FORMAT_FILES); fi
	$(UV) run --project client ruff format --config client/pyproject.toml client tests/python

check: check-c check-py

check-c:
	@if [ -n "$(C_FORMAT_FILES)" ]; then $(CLANG_FORMAT) --dry-run --Werror $(C_FORMAT_FILES); fi

check-py:
	$(UV) run --project client ruff check --config client/pyproject.toml client tests/python
	$(UV) run --project client ruff format --config client/pyproject.toml --check client tests/python

clean:
	rm -rf $(BUILD_DIR)

-include $(DEPS)
