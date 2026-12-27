CROSS_COMPILE ?= aarch64-linux-gnu-
CC = $(CROSS_COMPILE)gcc
HOSTCC ?= gcc

ENGINE = ../../graphics/engine

CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic -static
HOST_CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic

ARM_BUILD = ../../../build-arm64/mobile-graphics/home
HOST_BUILD = ../../../build-host/mobile-graphics/home

SOURCES = main.c smn-home.c smn-font.c smn-input.c smn-settings.c $(ENGINE)/smn-gfx.c
HEADERS = smn-home.h smn-font.h smn-input.h smn-settings.h $(ENGINE)/smn-gfx.h third_party/stb_truetype.h

.PHONY: all host clean

all: $(ARM_BUILD)/smn-home

$(ARM_BUILD)/smn-home: $(SOURCES) $(HEADERS)
	mkdir -p $(ARM_BUILD)
	$(CC) $(CFLAGS) -I$(ENGINE) $(SOURCES) -lm -o $@
	@echo "SMN HOME ARM64 BUILD SUCCESS"

host: $(HOST_BUILD)/smn-home

$(HOST_BUILD)/smn-home: $(SOURCES) $(HEADERS)
	mkdir -p $(HOST_BUILD)
	$(HOSTCC) $(HOST_CFLAGS) -I$(ENGINE) $(SOURCES) -lm -o $@
	@echo "SMN HOME HOST BUILD SUCCESS"

clean:
	rm -rf $(ARM_BUILD) $(HOST_BUILD)
