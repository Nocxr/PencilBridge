# Project settings; keep shared command semantics identical across repos.
PROJECT_NAME := PencilBridge
APP_NAME := PencilBridge
COMMAND_NAME := pencilbridge

# Shared C/C++ commands. Project-specific settings live above this block.
.DEFAULT_GOAL := all
.NOTPARALLEL:
CMAKE ?= cmake
CTEST ?= ctest
CONFIG ?= Release
GENERATOR ?= Ninja
BUILD_DIR ?= build
ARGS ?=
CMAKE_ARGS ?=
BUILD_ARGS ?=
EXTRA_EXECUTABLES ?=
TEST_COMMAND ?= $(CTEST) --test-dir "$(BUILD_DIR)" -C "$(CONFIG)" --output-on-failure --no-tests=error

ifeq ($(OS),Windows_NT)
ifneq ($(findstring Visual Studio,$(GENERATOR)),)
EXE ?= $(BUILD_DIR)/$(CONFIG)/$(APP_NAME).exe
else ifeq ($(GENERATOR),Ninja Multi-Config)
EXE ?= $(BUILD_DIR)/$(CONFIG)/$(APP_NAME).exe
else
EXE ?= $(BUILD_DIR)/$(APP_NAME).exe
endif
HELPER := powershell -NoProfile -ExecutionPolicy Bypass -File "scripts/Project-Commands.ps1"
STOP_CMD = $(HELPER) -Action Stop -Executable "$(EXE)" $(if $(strip $(EXTRA_EXECUTABLES)),-ExtraExecutables "$(EXTRA_EXECUTABLES)")
RUN_CMD = $(HELPER) -Action Run -Executable "$(EXE)" $(if $(strip $(ARGS)),-RunArguments "$(ARGS)")
CLEAN_CMD = $(HELPER) -Action Clean -BuildDir "$(BUILD_DIR)"
INSTALL_CMD ?= $(HELPER) -Action Install -Executable "$(EXE)" -CommandName "$(COMMAND_NAME)" -ProjectName "$(PROJECT_NAME)"
UNINSTALL_CMD ?= $(HELPER) -Action Uninstall -CommandName "$(COMMAND_NAME)"
else
STOP_CMD = $(CMAKE) -E false
RUN_CMD = $(CMAKE) -E false
CLEAN_CMD = $(CMAKE) -E false
INSTALL_CMD = $(CMAKE) -E false
UNINSTALL_CMD = $(CMAKE) -E false
endif

.PHONY: all help configure build run stop kill clean rebuild debug release test install uninstall
all: build

help:
	@echo "$(PROJECT_NAME): shared C/C++ Makefile commands"
	@echo "  make / make build   Configure and build (default: Release)"
	@echo "  make run            Build and launch; ARGS supplies arguments"
	@echo "  make stop / kill    Stop this checkout's running executable"
	@echo "  make clean          Stop and remove the build directory"
	@echo "  make rebuild        Clean and build; does not launch"
	@echo "  make debug/release  Build the selected configuration"
	@echo "  make test           Build and run existing tests; fail if none exist"
	@echo "  make install        Build and register a command pointing to this checkout"
	@echo "  make uninstall      Remove the registered command"
	@echo "  Overrides: CONFIG BUILD_DIR GENERATOR ARGS CMAKE_ARGS BUILD_ARGS"
	@echo "  Windows host only; HTTPS setup runs automatically on launch."

configure:
ifneq ($(OS),Windows_NT)
	@echo PencilBridge host requires Windows.
	@$(CMAKE) -E false
else
	$(CMAKE) -S . -B "$(BUILD_DIR)" -G "$(GENERATOR)" -DCMAKE_BUILD_TYPE="$(CONFIG)" $(CMAKE_ARGS)
endif

build: stop configure
	$(CMAKE) --build "$(BUILD_DIR)" --config "$(CONFIG)" --parallel $(BUILD_ARGS)

test: build
	$(TEST_COMMAND)

install: build
	$(INSTALL_CMD)

uninstall:
	$(UNINSTALL_CMD)

run: build
	$(RUN_CMD)

stop:
	$(STOP_CMD)

kill: stop

clean: stop
	$(CLEAN_CMD)

rebuild: clean
	$(MAKE) build

debug:
	$(MAKE) build CONFIG=Debug

release:
	$(MAKE) build CONFIG=Release
