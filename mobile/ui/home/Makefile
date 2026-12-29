CROSS_COMPILE ?= aarch64-linux-gnu-
CC = $(CROSS_COMPILE)gcc
HOSTCC ?= gcc

ENGINE = ../../graphics/engine
GFX_SOURCES = $(ENGINE)/smn-gfx.c $(ENGINE)/smn-kms.c
GFX_HEADERS = $(ENGINE)/smn-gfx.h $(ENGINE)/smn-kms.h $(ENGINE)/third_party/drm/drm.h $(ENGINE)/third_party/drm/drm_mode.h

CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic -static
HOST_CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic

ARM_BUILD = ../../../build-arm64/mobile-graphics/home
HOST_BUILD = ../../../build-host/mobile-graphics/home

SOURCES = main.c smn-home.c smn-font.c smn-input.c smn-lock.c smn-settings.c smn-motion.c smn-app-manager.c smn-ipc.c smn-task-view.c $(GFX_SOURCES)
HEADERS = smn-home.h smn-font.h smn-input.h smn-lock.h smn-settings.h smn-motion.h smn-files.h smn-app-manager.h smn-ipc.h smn-task-view.h $(GFX_HEADERS) third_party/stb_truetype.h

.PHONY: all host preview test clean

all: $(ARM_BUILD)/smn-home $(ARM_BUILD)/smn-files-app $(ARM_BUILD)/smn-settings-app

$(ARM_BUILD)/smn-home: $(SOURCES) $(HEADERS)
	mkdir -p $(ARM_BUILD)
	$(CC) $(CFLAGS) -I$(ENGINE) $(SOURCES) -lm -o $@
	@echo "SMN HOME ARM64 BUILD SUCCESS"

host: $(HOST_BUILD)/smn-home $(HOST_BUILD)/smn-files-app $(HOST_BUILD)/smn-settings-app

$(HOST_BUILD)/smn-home: $(SOURCES) $(HEADERS)
	mkdir -p $(HOST_BUILD)
	$(HOSTCC) $(HOST_CFLAGS) -I$(ENGINE) $(SOURCES) -lm -o $@
	@echo "SMN HOME HOST BUILD SUCCESS"

clean:
	rm -rf $(ARM_BUILD) $(HOST_BUILD)

PREVIEW = $(HOST_BUILD)/smn-home-preview
PREVIEW_SOURCES = host_preview.c smn-home.c smn-font.c $(GFX_SOURCES)
preview: $(PREVIEW)

$(PREVIEW): $(PREVIEW_SOURCES) $(HEADERS)
	mkdir -p $(HOST_BUILD)
	$(HOSTCC) $(HOST_CFLAGS) -I$(ENGINE) $(PREVIEW_SOURCES) -lm -o $@

test: host $(HOST_BUILD)/app-manager-test $(HOST_BUILD)/files-test $(HOST_BUILD)/home-test $(HOST_BUILD)/input-test $(HOST_BUILD)/lock-test $(HOST_BUILD)/session-test $(HOST_BUILD)/kms-session-test $(HOST_BUILD)/motion-test
	$(HOST_BUILD)/home-test
	$(HOST_BUILD)/input-test
	$(HOST_BUILD)/lock-test
	$(HOST_BUILD)/session-test
	$(HOST_BUILD)/kms-session-test
	$(HOST_BUILD)/motion-test
	$(HOST_BUILD)/files-test
	$(HOST_BUILD)/app-manager-test

$(HOST_BUILD)/home-test: tests/home_test.c smn-home.c smn-font.c $(GFX_SOURCES) $(HEADERS)
	mkdir -p $(HOST_BUILD)
	$(HOSTCC) $(HOST_CFLAGS) -I. -I$(ENGINE) tests/home_test.c smn-home.c smn-font.c $(GFX_SOURCES) -lm -o $@

$(HOST_BUILD)/input-test: tests/input_test.c smn-input.c smn-input.h
	mkdir -p $(HOST_BUILD)
	$(HOSTCC) $(HOST_CFLAGS) -I. tests/input_test.c smn-input.c -o $@

$(HOST_BUILD)/lock-test: tests/lock_test.c smn-lock.c smn-lock.h smn-input.h
	mkdir -p $(HOST_BUILD)
	$(HOSTCC) $(HOST_CFLAGS) -I. tests/lock_test.c smn-lock.c -o $@

$(HOST_BUILD)/session-test: tests/session_test.c $(SOURCES) $(HEADERS)
	mkdir -p $(HOST_BUILD)
	$(HOSTCC) $(HOST_CFLAGS) -I. -I$(ENGINE) tests/session_test.c $(filter-out main.c,$(SOURCES)) -lm -o $@

.PHONY: bench
bench: $(HOST_BUILD)/render-bench
	$(HOST_BUILD)/render-bench

$(HOST_BUILD)/render-bench: tests/render_bench.c $(SOURCES) $(HEADERS)
	mkdir -p $(HOST_BUILD)
	$(HOSTCC) $(HOST_CFLAGS) -I. -I$(ENGINE) tests/render_bench.c $(filter-out main.c,$(SOURCES)) -lm -o $@

$(HOST_BUILD)/kms-session-test: tests/kms_session_test.c $(ENGINE)/tests/kms_test.c $(SOURCES) $(HEADERS)
	mkdir -p $(HOST_BUILD)
	$(HOSTCC) $(HOST_CFLAGS) -I. -I$(ENGINE) tests/kms_session_test.c $(filter-out main.c $(ENGINE)/smn-kms.c,$(SOURCES)) -lm -o $@

$(HOST_BUILD)/motion-test: tests/motion_test.c smn-motion.c smn-motion.h
	mkdir -p $(HOST_BUILD)
	$(HOSTCC) $(HOST_CFLAGS) -I. tests/motion_test.c smn-motion.c -o $@

$(HOST_BUILD)/files-test: tests/files_test.c smn-files.c smn-home.c smn-font.c $(GFX_SOURCES) $(HEADERS)
	mkdir -p $(HOST_BUILD)
	$(HOSTCC) $(HOST_CFLAGS) -I. -I$(ENGINE) tests/files_test.c smn-files.c smn-home.c smn-font.c $(GFX_SOURCES) -lm -o $@

FILES_APP = smn-app-worker.c smn-ipc.c smn-files.c smn-home.c smn-font.c $(GFX_SOURCES)
SETTINGS_APP = smn-app-worker.c smn-ipc.c smn-settings.c smn-font.c $(GFX_SOURCES)

$(ARM_BUILD)/smn-files-app: $(FILES_APP) $(HEADERS)
	mkdir -p $(ARM_BUILD)
	$(CC) $(CFLAGS) -DSMN_WORKER_FILES -I$(ENGINE) $(FILES_APP) -lm -o $@

$(ARM_BUILD)/smn-settings-app: $(SETTINGS_APP) $(HEADERS)
	mkdir -p $(ARM_BUILD)
	$(CC) $(CFLAGS) -I$(ENGINE) $(SETTINGS_APP) -lm -o $@

$(HOST_BUILD)/smn-files-app: $(FILES_APP) $(HEADERS)
	mkdir -p $(HOST_BUILD)
	$(HOSTCC) $(HOST_CFLAGS) -DSMN_WORKER_FILES -I$(ENGINE) $(FILES_APP) -lm -o $@

$(HOST_BUILD)/smn-settings-app: $(SETTINGS_APP) $(HEADERS)
	mkdir -p $(HOST_BUILD)
	$(HOSTCC) $(HOST_CFLAGS) -I$(ENGINE) $(SETTINGS_APP) -lm -o $@

$(HOST_BUILD)/app-manager-test: tests/app_manager_test.c smn-app-manager.c smn-ipc.c $(GFX_SOURCES) $(HEADERS)
	mkdir -p $(HOST_BUILD)
	$(HOSTCC) $(HOST_CFLAGS) -I. -I$(ENGINE) tests/app_manager_test.c smn-app-manager.c smn-ipc.c $(GFX_SOURCES) -lm -o $@
