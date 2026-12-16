CC ?= cc
INSTALL ?= install
CPPFLAGS ?=
CFLAGS ?= -O2 -g
LDFLAGS ?=
LDLIBS ?= -lm
KILIX_GAME_SDK_DIR ?= third_party/kilix-game-sdk
KILIX_RENDER_3D_DIR ?= $(KILIX_GAME_SDK_DIR)/kilix-render-3d
PREFIX ?= /usr/local
bindir ?= $(PREFIX)/bin
datarootdir ?= $(PREFIX)/share
datadir ?= $(datarootdir)
mandir ?= $(datarootdir)/man
gamesdatadir ?= $(datadir)/kilix-billiards
docdir ?= $(datarootdir)/doc/kilix-billiards
DESTDIR ?=
BUILD_DIR = build
BIN_DIR = bin
# Keep compiler, instrumentation and renderer outputs inside the selected lane.
# The SDK fragments resolve the archive names as soon as they are included.
KILIX_GAME_KIT_BUILD_DIR ?= $(abspath $(BUILD_DIR)/sdk/kit)
KILIX_ASSETS_BUILD_DIR ?= $(abspath $(BUILD_DIR)/sdk/assets)
KILIX_RENDER_3D_BUILD_DIR ?= $(abspath $(BUILD_DIR)/sdk/render-3d)
include $(KILIX_GAME_SDK_DIR)/mk/kilix-game-sdk.mk
include $(KILIX_GAME_KIT_DIR)/mk/game-kit.mk
include $(KILIX_ASSETS_DIR)/mk/kilix-assets.mk
include $(KILIX_RENDER_3D_DIR)/mk/kilix-render-3d.mk

override CPPFLAGS += -Iinclude $(KILIX_GAME_KIT_CPPFLAGS) $(KILIX_RENDER_3D_CPPFLAGS) \
	$(KILIX_ASSETS_CPPFLAGS) \
	-D_DEFAULT_SOURCE -D_POSIX_C_SOURCE=200809L -DKB_DATA_DIR='"$(gamesdatadir)"'
override LDLIBS += $(KILIX_GAME_KIT_LDLIBS) $(KILIX_RENDER_3D_LDLIBS)
override LDLIBS += $(KILIX_ASSETS_LDLIBS)
WARNINGS = -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wformat=2
# No fused multiply-add: the simulation must give the same bits on every
# compiler and CPU (GCC already implies this with -std=c11; Clang does not).
override CFLAGS += -std=c11 -ffp-contract=off $(WARNINGS) -MMD -MP

BIN = $(BIN_DIR)/kilix-billiards
GPU_ALL_SRC = src/gpu_stub.c src/gpu_platform_wayland.c src/gpu_run_wayland.c src/gfx_gl.c
SRC_BASE = $(filter-out $(GPU_ALL_SRC),$(wildcard src/*.c src/physics/*.c))
ENABLE_GPU ?= auto
GPU_PACKAGES = wayland-client wayland-egl wayland-protocols xkbcommon egl gl
GPU_CAPABLE := $(shell pkg-config --exists $(GPU_PACKAGES) >/dev/null 2>&1 && command -v wayland-scanner >/dev/null 2>&1 && echo 1 || echo 0)
ifeq ($(ENABLE_GPU),1)
ifeq ($(GPU_CAPABLE),0)
$(error ENABLE_GPU=1 requires $(GPU_PACKAGES) and wayland-scanner)
endif
GPU_ENABLED := 1
else ifeq ($(ENABLE_GPU),0)
GPU_ENABLED := 0
else
GPU_ENABLED := $(GPU_CAPABLE)
endif
GPU_GENERATED_DIR = $(BUILD_DIR)/generated
GPU_PROTOCOL_XML = $(shell pkg-config --variable=pkgdatadir wayland-protocols 2>/dev/null)/stable/xdg-shell/xdg-shell.xml
GPU_PROTOCOL_HEADER = $(GPU_GENERATED_DIR)/xdg-shell-client-protocol.h
GPU_PROTOCOL_SOURCE = $(GPU_GENERATED_DIR)/xdg-shell-protocol.c
GPU_PROTOCOL_OBJ = $(GPU_GENERATED_DIR)/xdg-shell-protocol.o
KILIX_RENDER_3D_GL_LIB = $(KILIX_RENDER_3D_BUILD_DIR)/libkilix-render-3d-gl.a
ifeq ($(GPU_ENABLED),1)
SRC = $(SRC_BASE) src/gpu_platform_wayland.c src/gpu_run_wayland.c src/gfx_gl.c
GPU_EXTRA_OBJ = $(GPU_PROTOCOL_OBJ)
GPU_EXTRA_LIB = $(KILIX_RENDER_3D_GL_LIB)
override CPPFLAGS += -DKB_HAVE_GPU=1 -I$(GPU_GENERATED_DIR) $(shell pkg-config --cflags $(GPU_PACKAGES))
override LDLIBS += $(shell pkg-config --libs $(GPU_PACKAGES))
else
SRC = $(SRC_BASE) src/gpu_stub.c
endif
OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(SRC))
DEP = $(OBJ:.o=.d)
TEST_SRC = $(wildcard tests/test_*.c)
TEST_BINS = $(patsubst tests/%.c,$(BUILD_DIR)/tests/%,$(TEST_SRC))
TEST_FAST_NAMES = test_actions test_canvas test_audio test_audio_assets test_audio_runtime test_cli test_content test_detmath test_game test_input_adapter test_notice \
	test_paths test_persist test_profile
TEST_PHYSICS_NAMES = test_physics test_performance test_break
TEST_RULES_NAMES = test_rules test_scenarios test_pool test_session
TEST_REPLAY_NAMES = test_replay_verify
TEST_PROPERTY_NAMES = test_property
TEST_FUZZ_NAMES = test_fuzz_smoke
TEST_RENDER_NAMES = test_scene test_ball_texture test_render_assets
TEST_PLATFORM_NAMES = test_gpu test_gpu_platform test_wayland_lifecycle
test_bins = $(addprefix $(BUILD_DIR)/tests/,$(1))
DOC_FILES = README.md CHANGELOG.md docs/CONTENT.md docs/CONTROLS.md docs/RULES.md docs/SAVES.md
PACKAGE_VERSION = 0.3.3
PACKAGE_FLAVOR ?= portable
PACKAGE_NAME = kilix-billiards-$(PACKAGE_VERSION)-$(PACKAGE_FLAVOR)
PACKAGE_STAGE ?= $(abspath $(BUILD_DIR)/package-root)
PACKAGE_ARCHIVE ?= $(abspath build/$(PACKAGE_NAME).tar.gz)
PACKAGE_METADATA = docs/DEPENDENCIES-$(PACKAGE_FLAVOR).txt
RELEASE_BUILD_ROOT = $(abspath build/release)
RELEASE_BIN_ROOT = $(abspath bin/release)
INSTALL_STAGE = $(abspath $(BUILD_DIR)/install-root)
AUDIO_GENERATOR = $(BUILD_DIR)/tools/generate_audio
AUDIO_NAMES = break ball-contact cushion pocket foul win cue-soft cue-medium cue-hard \
	ball-contact-soft ball-contact-medium ball-contact-hard cushion-soft cushion-medium cushion-hard scratch turn loss \
	ui-move ui-confirm ambience music ui-back title-music match-music roll rack applause power-tick
AUDIO_ASSETS = $(addprefix assets/audio/,$(addsuffix .wav,$(AUDIO_NAMES)))
GRAPHICS_NAMES = felt wood cue room floor title emblem
GRAPHICS_ASSETS = $(addprefix assets/graphics/,$(addsuffix .png,$(GRAPHICS_NAMES)))
CONTACT_SHEET_DIR ?= $(BUILD_DIR)/contact-sheet
SCALAR_GOLDEN_SCENES = aim transform clipping depth uv lighting-material ball-orientation-livery shadow ui
INSTALL_MANIFEST_REL = $(patsubst /%,%,$(docdir))/.install-manifest.sha256
INSTALL_FILE_RELS = $(patsubst /%,%,$(bindir))/kilix-billiards \
	$(patsubst /%,%,$(gamesdatadir))/content/audio-cues.txt \
	$(patsubst /%,%,$(gamesdatadir))/content/render-assets-v1.json \
	$(patsubst /%,%,$(gamesdatadir))/content/rules-8ball-v1.json \
	$(patsubst /%,%,$(gamesdatadir))/content/table-standard-v1.json \
	$(patsubst /%,%,$(gamesdatadir))/content/physics-v1.json \
	$(patsubst /%,%,$(gamesdatadir))/content/physics-v2.json \
	$(patsubst /%,%,$(gamesdatadir))/content/physics-v3.json \
	$(patsubst /%,%,$(gamesdatadir))/assets/audio/PROVENANCE.md \
	$(patsubst /%,%,$(gamesdatadir))/assets/graphics/PROVENANCE.md \
	$(patsubst /%,%,$(gamesdatadir))/assets/graphics/prompts.json \
	$(addprefix $(patsubst /%,%,$(gamesdatadir))/assets/graphics/,$(notdir $(GRAPHICS_ASSETS))) \
	$(addprefix $(patsubst /%,%,$(gamesdatadir))/assets/audio/,$(notdir $(AUDIO_ASSETS))) \
	$(addprefix $(patsubst /%,%,$(docdir))/,$(notdir $(DOC_FILES))) \
	$(patsubst /%,%,$(docdir))/LICENSE \
	$(patsubst /%,%,$(mandir))/man6/kilix-billiards.6
CLANG ?= clang
SANITIZE_BUILD_DIR ?= $(abspath $(BUILD_DIR)/sanitize)
SANITIZE_BIN_DIR ?= $(abspath $(BIN_DIR)/sanitize)
ANALYZE_BUILD_DIR ?= $(abspath $(BUILD_DIR)/analyze)
ANALYZE_BIN_DIR ?= $(abspath $(BIN_DIR)/analyze)

.DEFAULT_GOAL := all

all: $(BIN)

$(BIN): $(OBJ) $(GPU_EXTRA_OBJ) $(KILIX_GAME_KIT_LIB) $(KILIX_ASSETS_LIB) $(KILIX_RENDER_3D_LIB) $(GPU_EXTRA_LIB)
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) -o $@ $(OBJ) $(GPU_EXTRA_OBJ) $(GPU_EXTRA_LIB) $(KILIX_RENDER_3D_LIB) $(KILIX_ASSETS_LIB) $(KILIX_GAME_KIT_LIB) $(LDLIBS)

# Make does not track the change in -DKB_HAVE_GPU when a caller reuses
# the same output directory for both backends (including test-clang).
GPU_MODE_STAMP = $(BUILD_DIR)/.gpu-$(GPU_ENABLED)
$(GPU_MODE_STAMP):
	@mkdir -p "$(@D)"
	@$(RM) "$(BUILD_DIR)/.gpu-0" "$(BUILD_DIR)/.gpu-1"
	@touch "$@"

$(OBJ): $(GPU_MODE_STAMP)

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

$(BUILD_DIR)/tests/%: tests/%.c $(filter-out $(BUILD_DIR)/src/main.o,$(OBJ)) $(GPU_EXTRA_OBJ) $(KILIX_GAME_KIT_LIB) $(KILIX_ASSETS_LIB) $(KILIX_RENDER_3D_LIB) $(GPU_EXTRA_LIB)
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< \
		$(filter-out $(BUILD_DIR)/src/main.o,$(OBJ)) $(GPU_EXTRA_OBJ) $(GPU_EXTRA_LIB) $(KILIX_RENDER_3D_LIB) $(KILIX_ASSETS_LIB) $(KILIX_GAME_KIT_LIB) $(LDLIBS)

$(GPU_PROTOCOL_HEADER): $(GPU_PROTOCOL_XML)
	@mkdir -p $(@D)
	wayland-scanner client-header $< $@

$(GPU_PROTOCOL_SOURCE): $(GPU_PROTOCOL_XML)
	@mkdir -p $(@D)
	wayland-scanner private-code $< $@

$(GPU_PROTOCOL_OBJ): $(GPU_PROTOCOL_SOURCE) $(GPU_PROTOCOL_HEADER)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $(GPU_PROTOCOL_SOURCE)

$(BUILD_DIR)/src/gpu_platform_wayland.o $(BUILD_DIR)/src/gpu_run_wayland.o: $(GPU_PROTOCOL_HEADER)

$(KILIX_RENDER_3D_GL_LIB): $(KILIX_RENDER_3D_DIR)/Makefile \
	$(KILIX_RENDER_3D_DIR)/src/renderer_gl.c $(wildcard $(KILIX_RENDER_3D_DIR)/include/*.h)
	$(MAKE) -C $(KILIX_RENDER_3D_DIR) BUILD_DIR="$(abspath $(KILIX_RENDER_3D_BUILD_DIR))" opengl

$(AUDIO_GENERATOR): tools/generate_audio.c src/audio.c include/kb_audio.h
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -ffp-contract=off $(LDFLAGS) -o $@ tools/generate_audio.c src/audio.c $(LDLIBS)

generate-audio: $(AUDIO_GENERATOR)
	$(INSTALL) -d assets/audio
	$(AUDIO_GENERATOR) assets/audio

check-audio: $(AUDIO_GENERATOR) $(AUDIO_ASSETS)
	tools/safe-rm-tree.sh "$(abspath $(BUILD_DIR)/audio-check)"
	$(INSTALL) -d "$(abspath $(BUILD_DIR)/audio-check)"
	$(AUDIO_GENERATOR) "$(abspath $(BUILD_DIR)/audio-check)"
	@set -eu; for name in $(AUDIO_NAMES); do \
		cmp "assets/audio/$$name.wav" "$(abspath $(BUILD_DIR)/audio-check)/$$name.wav"; \
	done

test-fast: $(call test_bins,$(TEST_FAST_NAMES))
	@set -eu; for test_bin in $^; do "$$test_bin"; done

test-physics: $(call test_bins,$(TEST_PHYSICS_NAMES))
	@set -eu; for test_bin in $^; do "$$test_bin"; done

test-rules: $(call test_bins,$(TEST_RULES_NAMES))
	@set -eu; for test_bin in $^; do "$$test_bin"; done

test-replay: $(call test_bins,$(TEST_REPLAY_NAMES))
	@set -eu; for test_bin in $^; do "$$test_bin"; done

test-property: $(call test_bins,$(TEST_PROPERTY_NAMES))
	@set -eu; for test_bin in $^; do "$$test_bin"; done

test-fuzz: $(call test_bins,$(TEST_FUZZ_NAMES))
	@set -eu; for test_bin in $^; do "$$test_bin"; done

test-render: $(call test_bins,$(TEST_RENDER_NAMES))
	@set -eu; for test_bin in $^; do "$$test_bin"; done

test-platform: $(call test_bins,$(TEST_PLATFORM_NAMES))
	@set -eu; for test_bin in $^; do "$$test_bin"; done

test-assets: check-audio $(BIN)
	KILIX_BILLIARDS_DATA_DIR="$(CURDIR)" $(BIN) --asset-check

test: test-fast test-physics test-rules test-replay test-fuzz test-render test-platform $(BIN)
	$(BIN) --selftest 1337 10
	$(BIN) --rules-test
	@if $(BIN) --selftest 1 0 >/dev/null 2>&1; then exit 1; fi

test-clang:
	@if command -v "$(CLANG)" >/dev/null 2>&1; then \
		$(MAKE) CC="$(CLANG)" BUILD_DIR="$(abspath build/clang)" \
			BIN_DIR="$(abspath bin/clang)" test; \
	else \
		echo "clang test skipped: $(CLANG) is unavailable"; \
	fi

sanitize:
	$(MAKE) BUILD_DIR="$(SANITIZE_BUILD_DIR)" BIN_DIR="$(SANITIZE_BIN_DIR)" clean
	$(MAKE) BUILD_DIR="$(SANITIZE_BUILD_DIR)" BIN_DIR="$(SANITIZE_BIN_DIR)" \
		CFLAGS='-O1 -g -std=c11 $(WARNINGS) -Werror \
		-fsanitize=address,undefined -fno-sanitize-recover=undefined \
		-fno-omit-frame-pointer -ffp-contract=off' \
		LDFLAGS='-fsanitize=address,undefined' test

install: $(BIN) $(AUDIO_ASSETS)
	$(INSTALL) -d "$(DESTDIR)$(bindir)" "$(DESTDIR)$(gamesdatadir)/content" \
		"$(DESTDIR)$(gamesdatadir)/assets/audio" "$(DESTDIR)$(gamesdatadir)/assets/graphics" "$(DESTDIR)$(docdir)" \
		"$(DESTDIR)$(mandir)/man6"
	$(INSTALL) -m 0755 $(BIN) "$(DESTDIR)$(bindir)/kilix-billiards"
	$(INSTALL) -m 0644 content/audio-cues.txt content/rules-8ball-v1.json \
		content/table-standard-v1.json "$(DESTDIR)$(gamesdatadir)/content/"
	$(INSTALL) -m 0644 content/physics-v1.json content/physics-v2.json content/physics-v3.json "$(DESTDIR)$(gamesdatadir)/content/"
	$(INSTALL) -m 0644 content/render-assets-v1.json "$(DESTDIR)$(gamesdatadir)/content/"
	$(INSTALL) -m 0644 assets/audio/PROVENANCE.md "$(DESTDIR)$(gamesdatadir)/assets/audio/"
	$(INSTALL) -m 0644 assets/graphics/PROVENANCE.md assets/graphics/prompts.json $(GRAPHICS_ASSETS) \
		"$(DESTDIR)$(gamesdatadir)/assets/graphics/"
	$(INSTALL) -m 0644 $(AUDIO_ASSETS) "$(DESTDIR)$(gamesdatadir)/assets/audio/"
	$(INSTALL) -m 0644 $(DOC_FILES) LICENSE "$(DESTDIR)$(docdir)/"
	$(INSTALL) -m 0644 docs/kilix-billiards.6 "$(DESTDIR)$(mandir)/man6/"
	tools/install-manifest.sh "$(DESTDIR)" "$(INSTALL_MANIFEST_REL)" $(INSTALL_FILE_RELS)

uninstall:
	tools/safe-uninstall.sh "$(DESTDIR)" "$(INSTALL_MANIFEST_REL)"
	@rmdir "$(DESTDIR)$(gamesdatadir)/content" \
		"$(DESTDIR)$(gamesdatadir)/assets/audio" \
		"$(DESTDIR)$(gamesdatadir)/assets/graphics" \
		"$(DESTDIR)$(gamesdatadir)/assets" "$(DESTDIR)$(gamesdatadir)" \
		"$(DESTDIR)$(docdir)" 2>/dev/null || :

test-install: all
	$(MAKE) DESTDIR="$(INSTALL_STAGE)" install
	@test -x "$(INSTALL_STAGE)$(bindir)/kilix-billiards"
	@test -r "$(INSTALL_STAGE)$(gamesdatadir)/content/audio-cues.txt"
	@test -r "$(INSTALL_STAGE)$(gamesdatadir)/content/rules-8ball-v1.json"
	@test -r "$(INSTALL_STAGE)$(gamesdatadir)/content/table-standard-v1.json"
	@test -r "$(INSTALL_STAGE)$(gamesdatadir)/content/physics-v1.json"
	@test -r "$(INSTALL_STAGE)$(gamesdatadir)/content/physics-v2.json"
	@test -r "$(INSTALL_STAGE)$(gamesdatadir)/content/physics-v3.json"
	@test -r "$(INSTALL_STAGE)$(gamesdatadir)/content/render-assets-v1.json"
	@test -r "$(INSTALL_STAGE)$(gamesdatadir)/assets/graphics/PROVENANCE.md"
	@test -r "$(INSTALL_STAGE)$(mandir)/man6/kilix-billiards.6"
	@set -eu; for name in $(AUDIO_NAMES); do \
		test -r "$(INSTALL_STAGE)$(gamesdatadir)/assets/audio/$$name.wav"; \
	done
	@KILIX_BILLIARDS_DATA_DIR="$(INSTALL_STAGE)$(gamesdatadir)" \
		"$(INSTALL_STAGE)$(bindir)/kilix-billiards" --selftest 1337 10
	@cd / && KILIX_BILLIARDS_DATA_DIR="$(INSTALL_STAGE)$(gamesdatadir)" \
		"$(INSTALL_STAGE)$(bindir)/kilix-billiards" --asset-check
	@! find "$(INSTALL_STAGE)" -type l -print -quit | grep -q .
	$(MAKE) DESTDIR="$(INSTALL_STAGE)" uninstall
	@test ! -e "$(INSTALL_STAGE)$(bindir)/kilix-billiards"

test-uninstall-safety: all
	tools/test-safe-rm-tree.sh
	tools/safe-rm-tree.sh "$(INSTALL_STAGE)"
	$(MAKE) DESTDIR="$(INSTALL_STAGE)" install
	@printf '\nlocal administrator note\n' >> "$(INSTALL_STAGE)$(docdir)/README.md"
	@if $(MAKE) DESTDIR="$(INSTALL_STAGE)" uninstall; then \
		echo "unsafe uninstall unexpectedly succeeded" >&2; exit 1; \
	fi
	@grep -q 'local administrator note' "$(INSTALL_STAGE)$(docdir)/README.md"
	$(INSTALL) -m 0644 README.md "$(INSTALL_STAGE)$(docdir)/README.md"
	$(MAKE) DESTDIR="$(INSTALL_STAGE)" uninstall
	@test ! -e "$(INSTALL_STAGE)$(docdir)/README.md"

test-package-lifecycle: package-portable
	tools/qualify-package-lifecycle.sh "$(abspath build/kilix-billiards-$(PACKAGE_VERSION)-portable.tar.gz)"

analyze:
	$(MAKE) BUILD_DIR="$(ANALYZE_BUILD_DIR)" BIN_DIR="$(ANALYZE_BIN_DIR)" clean
	$(MAKE) BUILD_DIR="$(ANALYZE_BUILD_DIR)" BIN_DIR="$(ANALYZE_BIN_DIR)" \
		CFLAGS='-O2 -g -std=c11 $(WARNINGS) -Werror -ffp-contract=off' test

# A user-supplied game output directory must never leak into the GL submake.
test-gpu-build-dir:
	@set -eu; stage=$$(mktemp -d); trap 'tools/safe-rm-tree.sh "$$stage"' EXIT; \
	$(MAKE) ENABLE_GPU=1 BUILD_DIR="$$stage/game" BIN_DIR="$$stage/bin" \
		KILIX_RENDER_3D_BUILD_DIR="$$stage/renderer" all; \
	test -s "$$stage/renderer/libkilix-render-3d-gl.a"; \
	test ! -f "$$stage/game/libkilix-render-3d-gl.a"; \
	for mode in 0 1; do \
		$(MAKE) ENABLE_GPU=$$mode BUILD_DIR="$$stage/game" BIN_DIR="$$stage/bin" \
			KILIX_RENDER_3D_BUILD_DIR="$$stage/renderer" all; \
		"$$stage/bin/kilix-billiards" --version; \
	done

test-build-lane-isolation: all
	@set -eu; normal_hash=$$(sha256sum "$(BIN)" | awk '{print $$1}'); \
	$(MAKE) sanitize >/dev/null; \
	test "$$(sha256sum "$(BIN)" | awk '{print $$1}')" = "$$normal_hash"; \
	$(MAKE) analyze >/dev/null; \
	test "$$(sha256sum "$(BIN)" | awk '{print $$1}')" = "$$normal_hash"; \
	$(MAKE) all >/dev/null

benchmark: $(BUILD_DIR)/tests/test_performance
	$(BUILD_DIR)/tests/test_performance

contact-sheet: all
	tools/safe-rm-tree.sh "$(CONTACT_SHEET_DIR)"
	mkdir -p "$(CONTACT_SHEET_DIR)/scalar" "$(CONTACT_SHEET_DIR)/gl"
	@for scene in $(SCALAR_GOLDEN_SCENES); do \
		$(BIN) --render-test "$(CONTACT_SHEET_DIR)/scalar" "$$scene" --renderer=scalar || exit $$?; \
	done
	$(BIN) --render-test "$(CONTACT_SHEET_DIR)/gl" aim --renderer=gl
	(cd "$(CONTACT_SHEET_DIR)/scalar" && sha256sum *.ppm) > "$(CONTACT_SHEET_DIR)/SCALAR-SHA256SUMS"
	diff -u tests/scalar-goldens.sha256 "$(CONTACT_SHEET_DIR)/SCALAR-SHA256SUMS"
	sha256sum "$(CONTACT_SHEET_DIR)/gl/aim.ppm" > "$(CONTACT_SHEET_DIR)/GL-SHA256SUMS"

_package: all
	tools/safe-rm-tree.sh "$(PACKAGE_STAGE)"
	$(MAKE) DESTDIR="$(PACKAGE_STAGE)" install
	@test -r "$(PACKAGE_METADATA)"
	$(INSTALL) -m 0644 "$(PACKAGE_METADATA)" \
		"$(PACKAGE_STAGE)$(docdir)/DEPENDENCIES.txt"
	tools/install-manifest.sh "$(PACKAGE_STAGE)" "$(INSTALL_MANIFEST_REL)" \
		$(INSTALL_FILE_RELS) $(patsubst /%,%,$(docdir))/DEPENDENCIES.txt
	@KILIX_BILLIARDS_DATA_DIR="$(PACKAGE_STAGE)$(gamesdatadir)" \
		"$(PACKAGE_STAGE)$(bindir)/kilix-billiards" --selftest 1337 10 >/dev/null
	@if test "$(PACKAGE_FLAVOR)" = portable; then \
		if readelf -d "$(PACKAGE_STAGE)$(bindir)/kilix-billiards" | \
			grep -Eq 'NEEDED.*(libwayland|libEGL|libGL|libxkbcommon)'; then \
			echo "portable binary unexpectedly links a native GPU dependency" >&2; exit 1; \
		fi; \
	else \
		for dependency in libwayland-client libwayland-egl libxkbcommon libEGL libGL; do \
			readelf -d "$(PACKAGE_STAGE)$(bindir)/kilix-billiards" | grep -q "NEEDED.*$$dependency" || { \
				echo "GPU binary is missing dependency $$dependency" >&2; exit 1; \
			}; \
		done; \
	fi
	@mkdir -p "$(dir $(PACKAGE_ARCHIVE))"
	tar --sort=name --mtime='UTC 2026-01-01' --owner=0 --group=0 --numeric-owner \
		--format=gnu -C "$(PACKAGE_STAGE)" -cf - . | gzip -n > "$(PACKAGE_ARCHIVE)"
	@tar -tzf "$(PACKAGE_ARCHIVE)" | grep -q './$(patsubst /%,%,$(bindir))/kilix-billiards'
	@tar -tzf "$(PACKAGE_ARCHIVE)" | grep -q './$(patsubst /%,%,$(mandir))/man6/kilix-billiards.6'
	@tar -tzf "$(PACKAGE_ARCHIVE)" | grep -q './$(patsubst /%,%,$(gamesdatadir))/assets/audio/win.wav'
	@tar -tzf "$(PACKAGE_ARCHIVE)" | grep -q './$(patsubst /%,%,$(gamesdatadir))/content/rules-8ball-v1.json'
	@tar -tzf "$(PACKAGE_ARCHIVE)" | grep -q './$(patsubst /%,%,$(gamesdatadir))/content/table-standard-v1.json'
	@tar -tzf "$(PACKAGE_ARCHIVE)" | grep -q './$(patsubst /%,%,$(gamesdatadir))/content/physics-v1.json'
	@tar -tzf "$(PACKAGE_ARCHIVE)" | grep -q './$(patsubst /%,%,$(gamesdatadir))/content/physics-v2.json'
	@tar -tzf "$(PACKAGE_ARCHIVE)" | grep -q './$(patsubst /%,%,$(gamesdatadir))/content/physics-v3.json'
	@tar -tzf "$(PACKAGE_ARCHIVE)" | grep -q './$(patsubst /%,%,$(docdir))/DEPENDENCIES.txt'

package: package-portable

package-portable:
	$(MAKE) ENABLE_GPU=0 PACKAGE_FLAVOR=portable \
		BUILD_DIR="$(RELEASE_BUILD_ROOT)/portable" BIN_DIR="$(RELEASE_BIN_ROOT)/portable" \
		PACKAGE_ARCHIVE="$(abspath build/kilix-billiards-$(PACKAGE_VERSION)-portable.tar.gz)" _package

package-gpu:
	$(MAKE) ENABLE_GPU=1 PACKAGE_FLAVOR=gpu \
		BUILD_DIR="$(RELEASE_BUILD_ROOT)/gpu" BIN_DIR="$(RELEASE_BIN_ROOT)/gpu" \
		PACKAGE_ARCHIVE="$(abspath build/kilix-billiards-$(PACKAGE_VERSION)-gpu.tar.gz)" _package

package-all: package-portable package-gpu

release-check-portable:
	$(MAKE) ENABLE_GPU=0 BUILD_DIR="$(RELEASE_BUILD_ROOT)/portable-check" \
		BIN_DIR="$(RELEASE_BIN_ROOT)/portable-check" test
	$(MAKE) ENABLE_GPU=0 BUILD_DIR="$(RELEASE_BUILD_ROOT)/portable-sanitize" \
		BIN_DIR="$(RELEASE_BIN_ROOT)/portable-sanitize" sanitize
	$(MAKE) ENABLE_GPU=0 BUILD_DIR="$(RELEASE_BUILD_ROOT)/portable-analyze" \
		BIN_DIR="$(RELEASE_BIN_ROOT)/portable-analyze" analyze
	$(MAKE) ENABLE_GPU=0 BUILD_DIR="$(RELEASE_BUILD_ROOT)/portable-install" \
		BIN_DIR="$(RELEASE_BIN_ROOT)/portable-install" test-install
	$(MAKE) package-portable

release-check-gpu: test-gpu-build-dir
	$(MAKE) ENABLE_GPU=1 BUILD_DIR="$(RELEASE_BUILD_ROOT)/gpu-check" \
		BIN_DIR="$(RELEASE_BIN_ROOT)/gpu-check" test
	$(MAKE) ENABLE_GPU=1 BUILD_DIR="$(RELEASE_BUILD_ROOT)/gpu-sanitize" \
		BIN_DIR="$(RELEASE_BIN_ROOT)/gpu-sanitize" sanitize
	$(MAKE) ENABLE_GPU=1 BUILD_DIR="$(RELEASE_BUILD_ROOT)/gpu-analyze" \
		BIN_DIR="$(RELEASE_BIN_ROOT)/gpu-analyze" analyze
	$(MAKE) ENABLE_GPU=1 BUILD_DIR="$(RELEASE_BUILD_ROOT)/gpu-install" \
		BIN_DIR="$(RELEASE_BIN_ROOT)/gpu-install" test-install
	$(MAKE) package-gpu

release-check: release-check-portable release-check-gpu test-property test-fuzz benchmark test-build-lane-isolation
	$(MAKE) check-audio
	$(MAKE) test-assets
	$(MAKE) test-uninstall-safety
	$(MAKE) test-package-lifecycle
	$(MAKE) test-clang

clean:
	tools/safe-rm-tree.sh "$(BUILD_DIR)" "$(BIN_DIR)"

.PHONY: all test test-fast test-physics test-rules test-replay test-property test-fuzz test-render test-platform \
	test-assets test-clang sanitize generate-audio check-audio install uninstall test-install \
	test-uninstall-safety test-package-lifecycle test-build-lane-isolation test-gpu-build-dir analyze benchmark \
	_package package package-portable package-gpu package-all release-check \
	release-check-portable release-check-gpu clean
-include $(DEP)
