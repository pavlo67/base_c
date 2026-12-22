APP ?= files
ROOT ?= .
PORT ?= 8080
CMAKE ?= cmake
BASE_DIR := $(abspath ..)
# APP_DIR and BUILD_DIR may point to an application outside base/apps
APP_DIR ?= $(BASE_DIR)/apps/$(APP)
BUILD_DIR ?= $(BASE_DIR)/_build/apps/$(APP)
INSTALL_PREFIX ?= $(BASE_DIR)/_build/apps-install/$(APP)
LINK_DIR ?= $(HOME)/bin
COMPONENTS_DIRECTORIES ?= $(BASE_DIR)/apps-components
# frontend development server (dev) and the running backend of a frontend-only application (test)
BACKEND_TARGET ?= http://127.0.0.1:8080
DEV_HOST ?= 127.0.0.1
BASE_URL ?=
.PHONY: build configure install run test dev clean
build: configure
	cmake --build $(BUILD_DIR) --parallel
configure:
	cmake -S $(APP_DIR) -B $(BUILD_DIR) -G 'Unix Makefiles' -DAPP_COMPONENTS_DIRECTORIES='$(COMPONENTS_DIRECTORIES)' \
		-DAPP_BACKEND_TARGET='$(BACKEND_TARGET)' -DAPP_DEV_HOST='$(DEV_HOST)' -DAPP_BASE_URL='$(BASE_URL)'
install: build
	cmake -S $(APP_DIR) -B $(BUILD_DIR) -DAPP_INSTALL_LINK_DIRECTORY=$(LINK_DIR)
	cmake --install $(BUILD_DIR) --prefix $(INSTALL_PREFIX)
run: build
	$(BUILD_DIR)/$(APP) "$(ROOT)" $(BUILD_DIR)/dist $(PORT)
test: build
	ctest --test-dir $(BUILD_DIR) --output-on-failure
dev: configure
	cmake --build $(BUILD_DIR) --target app_frontend_dev
clean:
	$(CMAKE) -E rm -rf $(BUILD_DIR) $(INSTALL_PREFIX)
