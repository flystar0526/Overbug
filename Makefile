CC ?= gcc
CLANG_FORMAT ?= clang-format
UV ?= uv
UV_RUN_FLAGS ?= $(if $(wildcard client/.venv),--offline,)
UV_RUN := $(UV) run $(UV_RUN_FLAGS) --project client

ASAN_OPTIONS ?= detect_leaks=1
UBSAN_OPTIONS ?= print_stacktrace=1:halt_on_error=1

BUILD_DIR ?= build
SERVER_BIN := $(BUILD_DIR)/overbug-server
READER_BIN := $(BUILD_DIR)/overbug-reader
TEST_C_BIN := $(BUILD_DIR)/test_c
TEST_C_SAN_BIN := $(BUILD_DIR)/test_c_san

COMMON_CFLAGS := -std=c11 -Wall -Wextra -Werror -O2 -MMD -MP -D_GNU_SOURCE -Iinclude
CFLAGS := $(COMMON_CFLAGS) -Iserver/include
READER_CFLAGS := $(COMMON_CFLAGS) -Ireader/include
READER_LDFLAGS ?=
TEST_CFLAGS := $(CFLAGS) -Ireader/include
SAN_FLAGS := -fsanitize=address,undefined -fno-omit-frame-pointer -g
LDFLAGS := -lpthread -lm

SERVER_LIB_SRCS := $(filter-out server/src/main.c,$(wildcard server/src/*.c))
SERVER_MAIN_SRC := server/src/main.c
READER_LIB_SRCS := $(filter-out reader/src/main.c,$(wildcard reader/src/*.c))
READER_MAIN_SRC := reader/src/main.c
TEST_C_SRCS := $(wildcard tests/c/*.c)

SERVER_LIB_OBJS := $(patsubst server/src/%.c,$(BUILD_DIR)/server/%.o,$(SERVER_LIB_SRCS))
SERVER_MAIN_OBJ := $(BUILD_DIR)/server/main.o
READER_LIB_OBJS := $(patsubst reader/src/%.c,$(BUILD_DIR)/reader/%.o,$(READER_LIB_SRCS))
READER_MAIN_OBJ := $(BUILD_DIR)/reader/main.o
READER_DEVICE_OBJ := $(BUILD_DIR)/reader/device.o
TEST_C_OBJS := $(patsubst tests/c/%.c,$(BUILD_DIR)/tests/%.o,$(TEST_C_SRCS))
SAN_SERVER_OBJS := $(patsubst server/src/%.c,$(BUILD_DIR)/san/server/%.o,$(SERVER_LIB_SRCS))
SAN_READER_DEVICE_OBJ := $(BUILD_DIR)/san/reader/device.o
SAN_TEST_OBJS := $(patsubst tests/c/%.c,$(BUILD_DIR)/san/tests/%.o,$(TEST_C_SRCS))
DEPS := $(SERVER_LIB_OBJS:.o=.d) $(SERVER_MAIN_OBJ:.o=.d) \
	$(READER_LIB_OBJS:.o=.d) $(READER_MAIN_OBJ:.o=.d) \
	$(TEST_C_OBJS:.o=.d) $(SAN_SERVER_OBJS:.o=.d) \
	$(SAN_READER_DEVICE_OBJ:.o=.d) $(SAN_TEST_OBJS:.o=.d)

C_FORMAT_FILES := $(filter-out %.mod.c,$(wildcard include/overbug/*.h server/include/overbug/*.h server/src/*.c \
	tests/c/*.h tests/c/*.c reader/include/*.h reader/src/*.c driver/*.c))

KDIR ?=
KDIR_ABS := $(if $(KDIR),$(abspath $(KDIR)))

.PHONY: all build test test-c test-san test-py format check check-c check-py driver kernel install-hooks clean

all: build

build: $(SERVER_BIN) $(READER_BIN)

$(SERVER_BIN): $(SERVER_LIB_OBJS) $(SERVER_MAIN_OBJ)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

$(READER_BIN): $(READER_LIB_OBJS) $(READER_MAIN_OBJ)
	@mkdir -p $(@D)
	$(CC) $(READER_CFLAGS) -o $@ $^ $(READER_LDFLAGS)

$(TEST_C_BIN): $(SERVER_LIB_OBJS) $(READER_DEVICE_OBJ) $(TEST_C_OBJS)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

$(TEST_C_SAN_BIN): $(SAN_SERVER_OBJS) $(SAN_READER_DEVICE_OBJ) $(SAN_TEST_OBJS)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(SAN_FLAGS) -o $@ $^ $(LDFLAGS)

$(BUILD_DIR)/server/%.o: server/src/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c -o $@ $<

$(BUILD_DIR)/reader/%.o: reader/src/%.c
	@mkdir -p $(@D)
	$(CC) $(READER_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/tests/%.o: tests/c/%.c
	@mkdir -p $(@D)
	$(CC) $(TEST_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/san/server/%.o: server/src/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(SAN_FLAGS) -c -o $@ $<

$(BUILD_DIR)/san/reader/%.o: reader/src/%.c
	@mkdir -p $(@D)
	$(CC) $(READER_CFLAGS) $(SAN_FLAGS) -c -o $@ $<

$(BUILD_DIR)/san/tests/%.o: tests/c/%.c
	@mkdir -p $(@D)
	$(CC) $(TEST_CFLAGS) $(SAN_FLAGS) -c -o $@ $<

test: test-c test-py

test-c: $(TEST_C_BIN)
	./$(TEST_C_BIN)

test-san: $(TEST_C_SAN_BIN)
	ASAN_OPTIONS="$(ASAN_OPTIONS)" UBSAN_OPTIONS="$(UBSAN_OPTIONS)" ./$(TEST_C_SAN_BIN)

test-py: $(SERVER_BIN) $(READER_BIN)
	OVERBUG_SERVER_BIN=$(CURDIR)/$(SERVER_BIN) OVERBUG_READER_BIN=$(CURDIR)/$(READER_BIN) $(UV_RUN) pytest tests/python

format:
	@if [ -n "$(C_FORMAT_FILES)" ]; then $(CLANG_FORMAT) -i $(C_FORMAT_FILES); fi
	$(UV_RUN) ruff format --config client/pyproject.toml client tests/python

check: check-c check-py

check-c:
	@if [ -n "$(C_FORMAT_FILES)" ]; then $(CLANG_FORMAT) --dry-run --Werror $(C_FORMAT_FILES); fi

check-py:
	$(UV_RUN) ruff check --config client/pyproject.toml client tests/python
	$(UV_RUN) ruff format --config client/pyproject.toml --check client tests/python
	$(UV_RUN) mypy --config-file client/pyproject.toml client/src tests/python

driver:
	$(MAKE) -C driver modules KDIR="$(KDIR_ABS)" $(if $(ARCH),ARCH="$(ARCH)") $(if $(CROSS_COMPILE),CROSS_COMPILE="$(CROSS_COMPILE)")

kernel:
	$(MAKE) -C kernel build KDIR="$(KDIR_ABS)" $(if $(ARCH),ARCH="$(ARCH)") $(if $(CROSS_COMPILE),CROSS_COMPILE="$(CROSS_COMPILE)")

install-hooks:
	git config core.hooksPath .githooks

clean:
	rm -rf $(BUILD_DIR)

-include $(DEPS)
