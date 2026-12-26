# The Makefile of an applications directory: every <APP> subdirectory is an independent apps-framework CMake project.
# A project keeps its own copy of this file in its applications directory; adjust the block below in the copy.

APPS_DIR := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))

# --- adjust in a copy ---
APP ?= manual
BUILD_ROOT ?= $(abspath $(APPS_DIR)/../../_build/apps-templates)
INSTALL_ROOT ?= $(abspath $(APPS_DIR)/../../_build/apps-templates-install)
COMPONENTS_DIRECTORIES ?= $(APPS_DIR)/_component_templates
# the directory of an executable symlink created by install; empty: no symlink
LINK_DIR ?=
# --- end ---

ROOT ?= .
PORT ?= 8080
CMAKE ?= cmake
# APP_DIR and BUILD_DIR may point to an application outside this directory
APP_DIR ?= $(APPS_DIR)/$(APP)
BUILD_DIR ?= $(BUILD_ROOT)/$(APP)
INSTALL_PREFIX ?= $(INSTALL_ROOT)/$(APP)
# run: the served frontend distribution (e.g. the build of a frontend-only application for its separate backend)
DIST ?= $(BUILD_DIR)/dist
# test: the running backend of a frontend-only application
BASE_URL ?=

.PHONY: build configure install run test watch clean
build: configure
	$(CMAKE) --build $(BUILD_DIR) --parallel
configure:
	$(CMAKE) -S $(APP_DIR) -B $(BUILD_DIR) -G 'Unix Makefiles' -DAPP_COMPONENTS_DIRECTORIES='$(COMPONENTS_DIRECTORIES)' \
		-DAPP_BASE_URL='$(BASE_URL)'
install: build
	$(CMAKE) -S $(APP_DIR) -B $(BUILD_DIR) -DAPP_INSTALL_LINK_DIRECTORY='$(LINK_DIR)'
	$(CMAKE) --install $(BUILD_DIR) --prefix $(INSTALL_PREFIX)
run: build
	$(BUILD_DIR)/$(APP) "$(ROOT)" $(DIST) $(PORT)
test: build
	ctest --test-dir $(BUILD_DIR) --output-on-failure
# rebuilds the frontend distribution after each source change; the running backend serves it (reload the page)
watch: configure
	$(CMAKE) --build $(BUILD_DIR) --target app_frontend_watch
clean:
	$(CMAKE) -E rm -rf $(BUILD_DIR) $(INSTALL_PREFIX)
