COMPONENT ?= files
ROOT ?= .
PORT ?= 8080
BASE_DIR := $(abspath ..)
APP_DIR := $(BASE_DIR)/apps
FRAMEWORK_DIR := $(BASE_DIR)/apps-framework
JS_DIR := $(FRAMEWORK_DIR)/js
COMPONENTS_DIR := $(BASE_DIR)/apps-components
BUILD_DIR := $(BASE_DIR)/_build/apps/$(COMPONENT)
DIST_DIR := $(BASE_DIR)/_build/apps-dist/$(COMPONENT)
.PHONY: build backend frontend run test clean
build: backend frontend
backend:
	cmake -S $(APP_DIR) -B $(BUILD_DIR) -G 'Unix Makefiles' -DCOMPONENT=$(COMPONENT)
	cmake --build $(BUILD_DIR) --parallel
frontend:
	cd $(JS_DIR) && COMPONENT=$(COMPONENT) JS_DIR=$(JS_DIR) COMPONENTS_DIR=$(COMPONENTS_DIR) APP_DIST_DIR=$(DIST_DIR) npx --no-install vite build --config $(JS_DIR)/vite.config.mjs
run:
	$(BUILD_DIR)/app_$(COMPONENT) "$(ROOT)" $(DIST_DIR) $(PORT)
test: build
	cd $(JS_DIR) && COMPONENT=$(COMPONENT) JS_DIR=$(JS_DIR) COMPONENTS_DIR=$(COMPONENTS_DIR) APP_BUILD_DIR=$(BASE_DIR)/_build/apps APP_DIST_DIR=$(BASE_DIR)/_build/apps-dist npx --no-install vitest run --config $(JS_DIR)/vite.config.mjs
clean:
	rm -rf $(BASE_DIR)/_build/apps $(BASE_DIR)/_build/apps-dist
