# Shortcuts over the CMake presets (CMakePresets.json). Linux; `make help` lists them.
#
#   make                         build (linux-clang-debug)
#   make test                    every unit test, no window or GPU
#   make editor                  the engine editor (hierarchy | game view | inspector)
#   make ui ARGS="--scale 2"     the editor UI, standalone
#   make PRESET=linux-gcc-dev    any target on another preset

PRESET ?= linux-clang-debug
ARGS   ?=
BUILD  := build/$(PRESET)
SHOT   ?= $(BUILD)/korin-ui.png
JOBS   ?= $(shell nproc 2>/dev/null || echo 4)

.PHONY: all configure build test test-ui test-gpu asan run editor ui showcase screenshot \
        format format-check tidy clean distclean help

all: build

configure:
	cmake --preset $(PRESET)

$(BUILD)/build.ninja:
	cmake --preset $(PRESET)

build: $(BUILD)/build.ninja
	cmake --build --preset $(PRESET)

test: build
	ctest --preset $(PRESET) -j $(JOBS)

test-ui: build
	ctest --preset $(PRESET) -j $(JOBS) -L ui

test-gpu: build
	ctest --test-dir $(BUILD) --output-on-failure -L gpu

asan:
	$(MAKE) test PRESET=linux-clang-asan

run: build
	./$(BUILD)/sandbox/sandbox $(ARGS)

editor: build
	./$(BUILD)/editor/korin_editor $(ARGS)

ui: build
	./$(BUILD)/ui/sandbox/korin_ui_sandbox $(ARGS)

showcase: build
	./$(BUILD)/ui/showcase/korin_ui_showcase $(ARGS)

screenshot: build
	./$(BUILD)/ui/sandbox/korin_ui_sandbox $(ARGS) --screenshot $(SHOT)
	./$(BUILD)/editor/korin_editor --screenshot $(BUILD)/korin-editor.png

# Same file set and clang-format version as CI (22.1.8).
format:
	git ls-files -- '*.h' '*.hpp' '*.cpp' ':!:vendor/**' | xargs clang-format -i

format-check:
	git ls-files -- '*.h' '*.hpp' '*.cpp' ':!:vendor/**' | xargs clang-format --dry-run --Werror

# Every translation unit of the build (generated headers need it), third-party code excluded.
tidy: build
	run-clang-tidy -p $(BUILD) -quiet -j $(JOBS) '^((?!/_deps/).)*$$'

clean:
	-cmake --build --preset $(PRESET) --target clean

distclean:
	rm -rf build

help:
	@echo "make [build]            configure if needed, then build $(PRESET)"
	@echo "make test               unit tests, no window or GPU (engine + ui)"
	@echo "make test-ui            ui tests only"
	@echo "make test-gpu           pixel tests: showcase, render_check, gl_check (needs a display)"
	@echo "make asan               unit tests under ASan + UBSan"
	@echo "make run                the game sandbox"
	@echo "make editor             korin_editor: hierarchy | game view | inspector"
	@echo "make ui ARGS=...        the editor UI standalone (e.g. ARGS=\"--scale 2 FILE\")"
	@echo "make showcase           every ui component, like the ImGui demo"
	@echo "make screenshot         one ui sandbox frame to SHOT=$(SHOT) (ARGS='--keys \":vsp<CR>\"'), and one editor frame"
	@echo "make format             clang-format every source in place"
	@echo "make format-check       what CI checks"
	@echo "make tidy               clang-tidy over the build's sources"
	@echo "make clean | distclean  clean $(PRESET) | remove build/"
	@echo "PRESET=<preset>         any of: cmake --list-presets"
