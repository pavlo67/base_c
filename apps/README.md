# Applications

See [info.md](../apps-framework/info.md) for the architecture, HTTP conventions and source style.

Requirements: C++17 compiler, CMake 3.20+, Unix Makefiles/GNU Make, Node.js/npm and JsonCpp development files. Install the shared frontend dependencies once:

```sh
cd apps-framework/js && npm install
```

## Application layout

Every application is an independent CMake project in `../apps/<name>/`. Component locations are supplied explicitly through `APP_COMPONENTS_DIRECTORIES`; the `Makefile` defaults `COMPONENTS_DIRECTORIES` to `../apps-components`. A component provides its own CMake target, backend composition description and independent HTTP contract test.

Every application has a handwritten `main.jsx`: it imports component controllers, selects a shell and connects the components.

In a Manual application `CMakeLists.txt` calls the framework helpers and `main.cpp` explicitly composes the backend routes.

In an Auto application the handwritten `CMakeLists.txt` calls the generator, while `app.yaml` declares the supported backend, frontend and selected components. The generator writes `_generated/main.cpp`, `_generated/app.cmake` and its application-level `make_and_install`; the generated CMake file calls the same helpers as a Manual application.

`../apps-framework/_apps_template/manual` and `../apps-framework/_apps_template/auto` are minimal files to copy into a new application directory. They are not framework build dependencies.

## Build, run, test and install

From `base`:

```sh
make -C apps build APP=files
make -C apps run APP=files ROOT=<absolute path for view>
make -C apps test APP=files
make -C apps install APP=files
```

Use additional or alternative component roots when preparing an application:

```sh
make -C apps build APP=files COMPONENTS_DIRECTORIES='/absolute/path/to/components;/another/components-root'
```

An application may set `APP_COMPONENTS_DIRECTORIES` before including `App.cmake` to override the Makefile default.

From `apps`, use its Makefile directly:

```sh
make build APP=files
make run APP=files ROOT=<absolute path for view>
make test APP=files
make install APP=files
```

Use `APP=images` for the generated example. Build output is `_build/apps/<app>`, installation defaults to `_build/apps-install/<app>`, and `install` creates an executable symlink in `~/bin`. Override `INSTALL_PREFIX` or `LINK_DIR` when required. The installed executable finds frontend resources through its installed `share/<app>` directory, so it does not require Node.js or a particular current directory at runtime. Each application has `make_and_install`: it invokes this Makefile with its fixed application name.

The equivalent direct CMake commands are:

```sh
cmake -S apps/files -B _build/apps/files -G 'Unix Makefiles'
cmake --build _build/apps/files
ctest --test-dir _build/apps/files --output-on-failure
cmake --install _build/apps/files
```

Open an individual `apps/<name>` directory in CLion. CMake reconfigures an Auto project after changes to its manifest, component descriptions or generator files. For a Manual project, it uses the same ordinary targets without Node-based source generation.

## From Auto to Manual

Copy the desired files from `_generated/` to the application directory, move the generated `app_backend`, `app_frontend`, `app_test` and `app_install` calls to its handwritten `CMakeLists.txt`, then remove `app_generate()` and the `include(_generated/app.cmake)` line. The resulting application continues to use the identical framework infrastructure.
