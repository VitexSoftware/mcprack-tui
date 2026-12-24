# Thin wrapper around CMake; sources, dependencies and tests are in CMakeLists.txt.

BUILD_TYPE ?= Release
JOBS ?= $(shell nproc 2>/dev/null || echo 2)
ARGS ?=

BUILD_DIR := build
ASAN_DIR := cmake-build-asan
SANITIZERS := -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer

.DEFAULT_GOAL := build
.PHONY: build test run sanitize clean help

build: ## Compile (default)
	cmake -S . -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=$(BUILD_TYPE)
	cmake --build $(BUILD_DIR) -j $(JOBS)

test: build ## Compile and run the tests
	ctest --test-dir $(BUILD_DIR) --output-on-failure

run: build ## Compile and start; ARGS=--envfile=PATH selects the instance
	$(BUILD_DIR)/mcprack-tui $(ARGS)

sanitize: ## Tests with AddressSanitizer and UBSan
	cmake -S . -B $(ASAN_DIR) -DCMAKE_BUILD_TYPE=Debug \
		-DCMAKE_CXX_FLAGS="$(SANITIZERS)" -DCMAKE_EXE_LINKER_FLAGS="$(SANITIZERS)"
	cmake --build $(ASAN_DIR) -j $(JOBS)
	ctest --test-dir $(ASAN_DIR) --output-on-failure

clean: ## Remove the build directories
	rm -rf build cmake-build-asan

help: ## List the targets
	@awk -F':.*## ' '/^[a-z]+:.*## / {printf "  make %-10s %s\n", $$1, $$2}' $(MAKEFILE_LIST)
	@echo "Variables: BUILD_TYPE=$(BUILD_TYPE) JOBS=$(JOBS) ARGS="
