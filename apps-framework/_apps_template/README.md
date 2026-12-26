# Application templates

See [info.md](../info.md) for the architecture, HTTP conventions and source style.

Requirements: C++17 compiler, CMake 3.20+, Unix Makefiles/GNU Make, Node.js/npm and JsonCpp development files. Install the shared frontend dependencies once:

```sh
cd apps-framework/js && npm ci
```

## Contents

| Directory | Example of |
| --- | --- |
| `manual/` | Manual application: handwritten `CMakeLists.txt` and backend `main.cpp` |
| `auto/` | Auto application: `app.yaml` and the generator (`_generated/main.cpp`, `_generated/app.cmake`, `make_and_install`) |
| `frontend/` | frontend-only application: its backend is another running process that serves its `dist/` |
| `external_backend/` | a simple separate cpp-httplib backend of `frontend/`: serves its `dist/` and the API component `example` |
| `_component_templates/example_files/` | component with its own C++ backend: model, contract, contract test, controller, view, keyboard commands |
| `_component_templates/example_commands/` | component with an external backend (`backend: external`): dynamic commands |
| `Makefile` | the Make entry point of an applications directory |

The templates are built in place by this directory's `Makefile`. They are not framework build dependencies.

## Build, run, test and install

From `base`:

```sh
make -C apps-framework/_apps_template build APP=manual
make -C apps-framework/_apps_template run APP=manual ROOT=<absolute path for view>
make -C apps-framework/_apps_template test APP=manual
make -C apps-framework/_apps_template install APP=manual
```

`APP=auto` is the generated example. The frontend-only example and its separate backend:

```sh
make -C apps-framework/_apps_template build APP=frontend
make -C apps-framework/_apps_template run APP=external_backend DIST=<base>/_build/apps-templates/frontend/dist PORT=8090
make -C apps-framework/_apps_template test APP=frontend BASE_URL=http://127.0.0.1:8090
```

Build output is `BUILD_ROOT/<app>` (`_build/apps-templates/<app>`); its frontend distribution is `dist/`. Installation goes to `INSTALL_ROOT/<app>`; with a non-empty `LINK_DIR`, `install` creates an executable symlink there. The installed executable finds frontend resources through its installed `share/<app>` directory, so it does not require Node.js or a particular current directory at runtime.

Every application has `make_and_install [build|install|watch]`: it invokes the `Makefile` of its parent directory with its fixed application name (the generator writes it for an Auto application).

There is no frontend development server. The backend serves the built distribution; `make watch APP=<app>` rebuilds it after each frontend source change (`vite build --watch`), then reload the page. A frontend-only application is served by its own backend, which serves the build `dist/` directly or the installed `share/<app>`.

Use additional or alternative component roots:

```sh
make -C apps-framework/_apps_template build APP=manual COMPONENTS_DIRECTORIES='/absolute/path/to/components;/another/components-root'
```

An application may set `APP_COMPONENTS_DIRECTORIES` before including `App.cmake` to override the Makefile default.

The equivalent direct CMake commands are:

```sh
cmake -S apps-framework/_apps_template/manual -B _build/apps-templates/manual -G 'Unix Makefiles' \
    -DAPP_COMPONENTS_DIRECTORIES=$PWD/apps-framework/_apps_template/_component_templates
cmake --build _build/apps-templates/manual
ctest --test-dir _build/apps-templates/manual --output-on-failure
cmake --install _build/apps-templates/manual --prefix _build/apps-templates-install/manual
```

Open an individual application directory in CLion. CMake reconfigures an Auto project after changes to its manifest, component descriptions or generator files.

## A new applications directory

A project that keeps its applications in its own directory keeps its own copies of this `Makefile` and of the applications' `make_and_install`; it does not call the `Makefile` of another project.

1. Copy `Makefile` into the applications directory and adjust its marked block: default `APP`, `BUILD_ROOT`, `INSTALL_ROOT`, `COMPONENTS_DIRECTORIES`, `LINK_DIR`.
2. Copy a template directory as `<applications directory>/<app>`, then:
   - rename `project(...)` in `CMakeLists.txt` to the directory name: the Makefile runs `BUILD_DIR/<app>`, the backend finds `share/<app>`;
   - adjust the relative `include(.../cmake/App.cmake)` path (and `Generate.cmake` for Auto);
   - in `make_and_install` set `APPS_DIR` to the absolute applications directory and `APP` to the application name;
   - set the application name passed to `runApp()` in `main.cpp`.
3. Copy the needed component templates into a component root and rename them (directory, `component:` of `contract.yaml`, `/api/<component>` paths, the registration function, the CMake target `app_component_<name>`). Adjust the relative framework include in `model.hpp`.

## From Auto to Manual

Copy the desired files from `_generated/` to the application directory, move the generated `app_backend`, `app_frontend`, `app_test` and `app_install` calls to its handwritten `CMakeLists.txt`, then remove `app_generate()` and the `include(_generated/app.cmake)` line. The resulting application continues to use the identical framework infrastructure.
