CROSS_COMPILE ?= aarch64-linux-gnu-
CC = $(CROSS_COMPILE)gcc

CFLAGS = -std=c11 -O2 -static \
         -Wall -Wextra -Wpedantic \
         -Wconversion -Wshadow -Werror

BUILD_DIR = ../../build-arm64/mobile-graphics/core
TARGET = $(BUILD_DIR)/smn-core

.PHONY: all

all: $(TARGET)

$(TARGET): smn-core.c
	mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) $< -o $@
	@echo "SMN CORE ARM64 BUILD SUCCESS"
