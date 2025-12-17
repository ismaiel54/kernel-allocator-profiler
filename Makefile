CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -g -O2
CFLAGS += -Iinclude
LDFLAGS = -lpthread

SRC_DIR = src
BUILD_DIR = build
BIN_DIR = bin

ALLOC_SRCS = $(SRC_DIR)/alloc/kap_allocator_default.c $(SRC_DIR)/alloc/buddy.c $(SRC_DIR)/alloc/slab.c $(SRC_DIR)/alloc/size_classes.c $(SRC_DIR)/alloc/arena.c
PROF_SRCS = $(SRC_DIR)/prof/kap_profiler.c
UTIL_SRCS = $(SRC_DIR)/util/kap_time.c $(SRC_DIR)/util/kap_hash.c

LIB_SRCS = $(ALLOC_SRCS) $(PROF_SRCS) $(UTIL_SRCS)
LIB_OBJS = $(LIB_SRCS:$(SRC_DIR)/%.c=$(BUILD_DIR)/%.o)

DEMO_SRC = cmd/demo/main.c
DEMO_OBJ = $(BUILD_DIR)/demo/main.o
DEMO_TARGET = $(BIN_DIR)/demo

TEST_SRC = tests/test_runner.c
TEST_OBJ = $(BUILD_DIR)/test_runner.o
TEST_TARGET = $(BIN_DIR)/tests

.PHONY: all clean test format sanitize

all: $(DEMO_TARGET) $(TEST_TARGET)

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/demo/%.o: cmd/demo/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/test_runner.o: tests/test_runner.c
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(DEMO_TARGET): $(DEMO_OBJ) $(LIB_OBJS)
	@mkdir -p $(BIN_DIR)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

$(TEST_TARGET): $(TEST_OBJ) $(LIB_OBJS)
	@mkdir -p $(BIN_DIR)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

test: $(TEST_TARGET)
	./$(TEST_TARGET)

clean:
	rm -rf $(BUILD_DIR) $(BIN_DIR)

format:
	@if command -v clang-format >/dev/null 2>&1; then \
		find . -name '*.c' -o -name '*.h' | xargs clang-format -i; \
	else \
		echo "clang-format not found, skipping format"; \
	fi

stacks: CFLAGS += -DKAP_ENABLE_STACKS
stacks: clean all

sanitize: CFLAGS += -fsanitize=address -fsanitize=undefined
sanitize: clean all

