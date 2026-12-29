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

GFX_SOURCES = smn-gfx.c smn-kms.c
HEADERS = smn-gfx.h smn-kms.h third_party/drm/drm.h third_party/drm/drm_mode.h
SOURCES = $(GFX_SOURCES) demo.c

TESTS = \
	$(TEST_BUILD_DIR)/rect_test \
	$(TEST_BUILD_DIR)/present_test \
	$(TEST_BUILD_DIR)/present_invalid_test \
        $(TEST_BUILD_DIR)/line_test \
	$(TEST_BUILD_DIR)/clip_test \
	$(TEST_BUILD_DIR)/rounded_rect_test \
	$(TEST_BUILD_DIR)/kms_test

.PHONY: all clean test test-sanitize

all: $(TARGET)

$(TARGET): $(SOURCES) $(HEADERS)
	mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) $(SOURCES) -o $(TARGET)
	@echo "SMN Graphics Engine: BUILD SUCCESS"

$(TEST_BUILD_DIR):
	mkdir -p $(TEST_BUILD_DIR)

$(TEST_BUILD_DIR)/rect_test: $(GFX_SOURCES) $(HEADERS) tests/rect_test.c | $(TEST_BUILD_DIR)
	$(HOSTCC) $(HOST_TEST_CFLAGS) -I. $(GFX_SOURCES) tests/rect_test.c -o $@

$(TEST_BUILD_DIR)/present_test: $(GFX_SOURCES) $(HEADERS) tests/present_test.c | $(TEST_BUILD_DIR)
	$(HOSTCC) $(HOST_TEST_CFLAGS) -I. $(GFX_SOURCES) tests/present_test.c -o $@

$(TEST_BUILD_DIR)/present_invalid_test: $(GFX_SOURCES) $(HEADERS) tests/present_invalid_test.c | $(TEST_BUILD_DIR)
	$(HOSTCC) $(HOST_TEST_CFLAGS) -I. $(GFX_SOURCES) tests/present_invalid_test.c -o $@

$(TEST_BUILD_DIR)/line_test: $(GFX_SOURCES) $(HEADERS) tests/line_test.c | $(TEST_BUILD_DIR)
	$(HOSTCC) $(HOST_TEST_CFLAGS) -I. $(GFX_SOURCES) tests/line_test.c -o $@

$(TEST_BUILD_DIR)/clip_test: $(GFX_SOURCES) $(HEADERS) tests/clip_test.c | $(TEST_BUILD_DIR)
	$(HOSTCC) $(HOST_TEST_CFLAGS) -I. $(GFX_SOURCES) tests/clip_test.c -o $@

$(TEST_BUILD_DIR)/rounded_rect_test: $(GFX_SOURCES) $(HEADERS) tests/rounded_rect_test.c | $(TEST_BUILD_DIR)
	$(HOSTCC) $(HOST_TEST_CFLAGS) -I. $(GFX_SOURCES) tests/rounded_rect_test.c -o $@

$(TEST_BUILD_DIR)/kms_test: $(GFX_SOURCES) $(HEADERS) tests/kms_test.c | $(TEST_BUILD_DIR)
	$(HOSTCC) $(HOST_TEST_CFLAGS) -I. smn-gfx.c tests/kms_test.c -o $@

test: $(TESTS)
	@echo "===== SMN GFX TEST SUITE ====="
	@$(TEST_BUILD_DIR)/rect_test
	@$(TEST_BUILD_DIR)/present_test
	@$(TEST_BUILD_DIR)/present_invalid_test
	@$(TEST_BUILD_DIR)/line_test
	@$(TEST_BUILD_DIR)/clip_test
	@$(TEST_BUILD_DIR)/rounded_rect_test
	@$(TEST_BUILD_DIR)/kms_test
	@echo "===== ALL TESTS PASSED ====="

test-sanitize: | $(TEST_BUILD_DIR)
	$(HOSTCC) $(SANITIZER_FLAGS) -I. $(GFX_SOURCES) tests/rect_test.c -o $(TEST_BUILD_DIR)/rect_test_asan
	$(HOSTCC) $(SANITIZER_FLAGS) -I. $(GFX_SOURCES) tests/present_test.c -o $(TEST_BUILD_DIR)/present_test_asan
	$(HOSTCC) $(SANITIZER_FLAGS) -I. $(GFX_SOURCES) tests/present_invalid_test.c -o $(TEST_BUILD_DIR)/present_invalid_test_asan
	$(HOSTCC) $(SANITIZER_FLAGS) -I. $(GFX_SOURCES) tests/line_test.c -o $(TEST_BUILD_DIR)/line_test_asan
	$(HOSTCC) $(SANITIZER_FLAGS) -I. $(GFX_SOURCES) tests/clip_test.c -o $(TEST_BUILD_DIR)/clip_test_asan
	$(HOSTCC) $(SANITIZER_FLAGS) -I. $(GFX_SOURCES) tests/rounded_rect_test.c -o $(TEST_BUILD_DIR)/rounded_rect_test_asan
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
