CROSS_COMPILE ?= aarch64-linux-gnu-
CC = $(CROSS_COMPILE)gcc
HOSTCC ?= gcc

CFLAGS = -static -O2 -Wall -Wextra
HOST_TEST_CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic
SANITIZER_FLAGS = -std=c11 -O1 -g -Wall -Wextra \
	-fsanitize=address,undefined -fno-omit-frame-pointer

BUILD_DIR = ../../../build-arm64/mobile-graphics/engine
TEST_BUILD_DIR = ../../../build-host/mobile-graphics/engine/tests

TARGET = $(BUILD_DIR)/smn-gfx-demo

SOURCES = smn-gfx.c demo.c
HEADERS = smn-gfx.h

TESTS = \
	$(TEST_BUILD_DIR)/rect_test \
	$(TEST_BUILD_DIR)/present_test \
	$(TEST_BUILD_DIR)/present_invalid_test \
        $(TEST_BUILD_DIR)/line_test \
	$(TEST_BUILD_DIR)/clip_test \
	$(TEST_BUILD_DIR)/rounded_rect_test

.PHONY: all clean test test-sanitize

all: $(TARGET)

$(TARGET): $(SOURCES) $(HEADERS)
	mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) $(SOURCES) -o $(TARGET)
	@echo "SMN Graphics Engine: BUILD SUCCESS"

$(TEST_BUILD_DIR):
	mkdir -p $(TEST_BUILD_DIR)

$(TEST_BUILD_DIR)/rect_test: smn-gfx.c smn-gfx.h tests/rect_test.c | $(TEST_BUILD_DIR)
	$(HOSTCC) $(HOST_TEST_CFLAGS) -I. smn-gfx.c tests/rect_test.c -o $@

$(TEST_BUILD_DIR)/present_test: smn-gfx.c smn-gfx.h tests/present_test.c | $(TEST_BUILD_DIR)
	$(HOSTCC) $(HOST_TEST_CFLAGS) -I. smn-gfx.c tests/present_test.c -o $@

$(TEST_BUILD_DIR)/present_invalid_test: smn-gfx.c smn-gfx.h tests/present_invalid_test.c | $(TEST_BUILD_DIR)
	$(HOSTCC) $(HOST_TEST_CFLAGS) -I. smn-gfx.c tests/present_invalid_test.c -o $@

$(TEST_BUILD_DIR)/line_test: smn-gfx.c smn-gfx.h tests/line_test.c | $(TEST_BUILD_DIR)
	$(HOSTCC) $(HOST_TEST_CFLAGS) -I. smn-gfx.c tests/line_test.c -o $@

$(TEST_BUILD_DIR)/clip_test: smn-gfx.c smn-gfx.h tests/clip_test.c | $(TEST_BUILD_DIR)
	$(HOSTCC) $(HOST_TEST_CFLAGS) -I. smn-gfx.c tests/clip_test.c -o $@

$(TEST_BUILD_DIR)/rounded_rect_test: smn-gfx.c smn-gfx.h tests/rounded_rect_test.c | $(TEST_BUILD_DIR)
	$(HOSTCC) $(HOST_TEST_CFLAGS) -I. smn-gfx.c tests/rounded_rect_test.c -o $@

test: $(TESTS)
	@echo "===== SMN GFX TEST SUITE ====="
	@$(TEST_BUILD_DIR)/rect_test
	@$(TEST_BUILD_DIR)/present_test
	@$(TEST_BUILD_DIR)/present_invalid_test
	@$(TEST_BUILD_DIR)/line_test
	@$(TEST_BUILD_DIR)/clip_test
	@$(TEST_BUILD_DIR)/rounded_rect_test
	@echo "===== ALL TESTS PASSED ====="

test-sanitize: | $(TEST_BUILD_DIR)
	$(HOSTCC) $(SANITIZER_FLAGS) -I. smn-gfx.c tests/rect_test.c -o $(TEST_BUILD_DIR)/rect_test_asan
	$(HOSTCC) $(SANITIZER_FLAGS) -I. smn-gfx.c tests/present_test.c -o $(TEST_BUILD_DIR)/present_test_asan
	$(HOSTCC) $(SANITIZER_FLAGS) -I. smn-gfx.c tests/present_invalid_test.c -o $(TEST_BUILD_DIR)/present_invalid_test_asan
	$(HOSTCC) $(SANITIZER_FLAGS) -I. smn-gfx.c tests/line_test.c -o $(TEST_BUILD_DIR)/line_test_asan
	$(HOSTCC) $(SANITIZER_FLAGS) -I. smn-gfx.c tests/clip_test.c -o $(TEST_BUILD_DIR)/clip_test_asan
	$(HOSTCC) $(SANITIZER_FLAGS) -I. smn-gfx.c tests/rounded_rect_test.c -o $(TEST_BUILD_DIR)/rounded_rect_test_asan
	$(TEST_BUILD_DIR)/rect_test_asan
	$(TEST_BUILD_DIR)/present_test_asan
	$(TEST_BUILD_DIR)/present_invalid_test_asan
	$(TEST_BUILD_DIR)/line_test_asan
	$(TEST_BUILD_DIR)/clip_test_asan
	$(TEST_BUILD_DIR)/rounded_rect_test_asan
	@echo "===== ALL SANITIZER TESTS PASSED ====="

clean:
	rm -f $(TARGET)
	rm -rf $(TEST_BUILD_DIR)
