# Shortcuts for the CMake presets. `make help` lists the targets.
#
#   make              build (debug)
#   make test         unit tests, no window or GPU (core + Lua)
#   make run          build and start the sandbox
#   make showcase     build and start the component showcase
#   make run ARGS="--scale 2 --config my.lua"
#   make screenshot ARGS='--keys ":vsp<CR>~help<CR>"'   (quote keys with <...>)

PRESET ?= debug
ARGS   ?=
BUILD  := build/$(PRESET)
SHOT   ?= sandbox.png

.PHONY: all configure build release test test-gpu test-all asan tests-only \
        run screenshot showcase clean distclean help

all: build

configure:
	cmake --preset $(PRESET)

$(BUILD)/build.ninja:
	cmake --preset $(PRESET)

build: $(BUILD)/build.ninja
	cmake --build --preset $(PRESET)

release:
	$(MAKE) build PRESET=release

test: build
	ctest --test-dir $(BUILD) --output-on-failure -LE gpu

test-gpu: build
	ctest --test-dir $(BUILD) --output-on-failure -L gpu

test-all: test test-gpu

asan:
	$(MAKE) test PRESET=asan

tests-only:
	$(MAKE) test PRESET=tests-only

run: build
	./$(BUILD)/sandbox/sandbox $(ARGS)

screenshot: build
	./$(BUILD)/sandbox/sandbox $(ARGS) --screenshot $(SHOT)

showcase: build
	./$(BUILD)/showcase/showcase $(ARGS)

clean:
	-cmake --build --preset $(PRESET) --target clean

distclean:
	rm -rf build

help:
	@echo "make [build]          build ($(PRESET))"
	@echo "make release          build with the release preset"
	@echo "make test             unit tests, no window or GPU (core + Lua)"
	@echo "make test-gpu         render_check pixel tests (needs a GPU)"
	@echo "make test-all         both"
	@echo "make asan             unit tests under ASan + UBSan"
	@echo "make tests-only       tests without SDL / Vulkan"
	@echo "make run ARGS=...     start the sandbox (e.g. ARGS=\"--scale 2\")"
	@echo "make screenshot       one sandbox frame to SHOT=$(SHOT)"
	@echo "make showcase         start the component showcase (like the ImGui demo)"
	@echo "make clean            clean the $(PRESET) build"
	@echo "make distclean        remove build/"
	@echo "PRESET=debug|release|asan|tests-only picks the build dir"
