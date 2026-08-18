CC ?= cc
CPPFLAGS ?=
CFLAGS ?= -O2 -g
LDFLAGS ?=
LDLIBS ?= -lm
KILIX_GAME_SDK_DIR ?= third_party/kilix-game-sdk
KILIX_RENDER_3D_DIR ?= $(KILIX_GAME_SDK_DIR)/kilix-render-3d
include $(KILIX_GAME_SDK_DIR)/mk/kilix-game-sdk.mk
include $(KILIX_GAME_KIT_DIR)/mk/game-kit.mk
include $(KILIX_RENDER_3D_DIR)/mk/kilix-render-3d.mk

override CPPFLAGS += -Iinclude $(KILIX_GAME_KIT_CPPFLAGS) $(KILIX_RENDER_3D_CPPFLAGS) \
	-D_DEFAULT_SOURCE -D_POSIX_C_SOURCE=200809L
override LDLIBS += $(KILIX_GAME_KIT_LDLIBS) $(KILIX_RENDER_3D_LDLIBS)
WARNINGS = -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wformat=2
override CFLAGS += -std=c11 $(WARNINGS) -MMD -MP

BUILD_DIR = build
BIN_DIR = bin
BIN = $(BIN_DIR)/kilix-billiards
SRC = $(wildcard src/*.c src/physics/*.c)
OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(SRC))
DEP = $(OBJ:.o=.d)
TEST_SRC = $(wildcard tests/test_*.c)
TEST_BINS = $(patsubst tests/%.c,$(BUILD_DIR)/tests/%,$(TEST_SRC))

.DEFAULT_GOAL := all

all: $(BIN)

$(BIN): $(OBJ) $(KILIX_GAME_KIT_LIB) $(KILIX_RENDER_3D_LIB)
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) -o $@ $(OBJ) $(KILIX_RENDER_3D_LIB) $(KILIX_GAME_KIT_LIB) $(LDLIBS)

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

$(BUILD_DIR)/tests/%: tests/%.c $(filter-out $(BUILD_DIR)/src/main.o,$(OBJ)) $(KILIX_GAME_KIT_LIB) $(KILIX_RENDER_3D_LIB)
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< \
		$(filter-out $(BUILD_DIR)/src/main.o,$(OBJ)) $(KILIX_RENDER_3D_LIB) $(KILIX_GAME_KIT_LIB) $(LDLIBS)

test: $(TEST_BINS) $(BIN)
	@set -eu; for test_bin in $(TEST_BINS); do "$$test_bin"; done
	$(BIN) --selftest 1337 10
	@if $(BIN) --selftest 1 0 >/dev/null 2>&1; then exit 1; fi

sanitize:
	$(MAKE) clean
	$(MAKE) CFLAGS='-O1 -g -std=c11 $(WARNINGS) -Werror \
		-fsanitize=address,undefined -fno-sanitize-recover=undefined \
		-fno-omit-frame-pointer -ffp-contract=off' \
		LDFLAGS='-fsanitize=address,undefined' test

clean:
	rm -rf $(BUILD_DIR) $(BIN_DIR)

.PHONY: all test sanitize clean
-include $(DEP)
