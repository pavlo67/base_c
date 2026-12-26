# Framework architecture and repository conventions

This repository is a draft reusable framework for small, component-oriented applications, with example components and applications. Preserve the architectural decisions below when modifying it or using it as a template. Keep the framework straightforward and independent of its consumers. Do not silently change agreed conventions; discuss changes first. Sections marked **Proposed** are not binding decisions.

## 1. Goals and boundaries

- Build reusable, independent vertical components, each containing its backend, frontend, contract and tests.
- Standardize the application shell, UI conventions, HTTP interaction, build commands and test infrastructure, not the application-specific logic.
- Keep the backend and frontend independently replaceable. In particular, a future C++ to Go migration must not require changing the HTTP contract or its independent tests; JS/JSX to TS/TSX should be possible without replacing the frontend build infrastructure.
- The root builds a reusable framework library only. Components and apps are examples and are not dependencies of the framework. Avoid plugin discovery, generic base classes and global state management unless a concrete requirement arises. Optional generation may produce ordinary application source files from an application manifest; it is never required by a Manual application and is not a replacement build system.

## 2. Component architecture (MVC-inspired)

| Part | Responsibility |
| --- | --- |
| Model (`model.cpp`, optional `model.hpp`) | Backend domain logic and HTTP handlers. Keep transport and domain logic distinguishable. No knowledge of frontend implementation. |
| Controller (`controller.js`) | Frontend state, HTTP requests, response processing, errors, events, polling and lifecycle as needed. No JSX rendering. |
| View (`view.jsx`) | Pure presentation: receive data and callbacks; render UI and forward user events. No direct HTTP requests, endpoint knowledge or business logic. |
| Style (`style.css`, optional) | Component styles, imported by `view.jsx`. The framework `js/style.css` contains only common styles and framework building blocks (e.g. `.shared-toolbar`: a container whose components, each with a `<section>` root, put their `<header>`s into one shared first row followed by the group gap `--group-gap`). |
| Contract (`contract.yaml`) | Language-independent description of the public HTTP interface and data structures. |
| Tests (`contract.test.js`) | Independent black-box tests through the public HTTP interface, using the contract and checking behavior. |

This is a project-specific MVC-inspired division, not a requirement to follow classical MVC terminology. The controller lives on the frontend; the model includes server handlers. Components should not depend on each other's implementation details or on the application composition: everything a component receives from other components comes through its `initialParameters`.

Framework and component frontend modules import framework files through the `@app-framework/...` alias, never through relative paths.

The application frontend entry `main.jsx` (mandatory in every application, always handwritten) is the frontend composition point. It imports component controllers, selects a shell, connects components through `initialParameters` and calls `renderApp()`. A shell is a pure layout component without knowledge of any component.

## 3. Technology stack

- Backend: C++ (C++17 in this draft), cpp-httplib, JsonCpp (`json/json.h`).
- Frontend: JavaScript controller, JSX view, Preact, npm; Vite builds the distribution (no development server).
- Backend build: CMake, Unix Makefiles generator, GNU Make. Retain CMake for CLion integration. No Ninja requirement.
- Application orchestration: GNU Make, the `Makefile` of each applications directory (a copy of `_apps_template/Makefile`). Do not duplicate C++ compilation rules.
- Tests: Node.js and Vitest, including independent backend HTTP tests. No Python or separate Jest installation.
- Contracts: YAML containing standard JSON Schema Draft 2020-12; Ajv (2020-12 implementation) and `yaml` for reading/validating contracts in tests.
- Keep runtime dependencies small. Node.js is a development/build/test dependency, not a requirement for serving the production C++ application.

## 4. HTTP API — agreed permanent conventions

This is an HTTP command/resource API, not an attempt to conform to REST ideology. Do not introduce additional application methods merely to follow REST conventions.

| Method | Meaning | Parameters |
| --- | --- | --- |
| GET | Read information without changing application state | URL query; no body |
| POST | Execute commands, create or change data | JSON body; no query parameters |
| DELETE | Delete a resource; idempotent effect | URL query; no body |

Only GET, POST and DELETE are used for application operations. HEAD and OPTIONS may be handled as HTTP infrastructure. GET responses may be cacheable under HTTP rules; POST is normally not cached (explicit caching is possible under the standard); DELETE responses are not cacheable. For dynamic application data use `Cache-Control: no-store` as the proposed default. Do not confuse HTTP protocol capabilities with the stricter application conventions above.

**Every successful application operation returns HTTP 200 OK**, regardless of method or whether the response has a body. Do not use 201, 202 or 204 as alternative success codes. When a JSON response schema exists, return JSON conforming to it; when no response is specified, return an empty body with status 200. Clients must not blindly parse an empty body as JSON.

Every backend serves `GET /api/health` (200, empty body); the frontend `renderApp()` uses it to check backend availability. `renderApp()` shows a warning while the backend is unavailable and counts the backend sessions: `useBackendSession()` (`js/app.jsx`) returns a number incremented each time the backend becomes available again; a component that holds backend state lists it in the dependencies of its loading effect, so it reloads automatically after a backend restart.

Use HTTP 4xx/5xx for errors. Use a common JSON error object, e.g. `{"code":"INVALID_PATH","message":"Path unavailable"}`. Return successful data directly, without redundant `success`, `ok` or `data` envelopes (unless a field has actual domain meaning). Use `/api/<component>/<endpoint>` to namespace component APIs. JSON requests/responses use `application/json`.

## 5. Contracts

Use a deliberately small subset of standard JSON Schema, not a new schema dialect. Do not require OpenAPI or invent a schema validator. The small HTTP envelope is project-specific; schemas within it are standard.

```yaml
component: example
endpoints:
  GET /state:
    query:
      type: object
      properties:
        channel: {type: integer, minimum: 0}
      required: [channel]
      additionalProperties: false
    response:
      type: object
      properties:
        enabled: {type: boolean}
      required: [enabled]
      additionalProperties: false
  POST /start:
    body:
      type: object
      properties:
        channel: {type: integer}
      required: [channel]
      additionalProperties: false
  DELETE /preset:
    query:
      type: object
      properties:
        id: {type: integer}
      required: [id]
      additionalProperties: false
```

Endpoint keys consist of HTTP method and component-relative path. `query` describes URL parameters; `body` describes JSON request bodies; `response` describes JSON success bodies. The component name supplies the `/api/<component>` prefix. No `body` for GET/DELETE; no `query` for POST. A missing response schema means empty 200 response, except for an explicitly agreed non-JSON extension.

**Proposed initial schema profile:** `type`, `properties`, `required`, `additionalProperties`, `items`, `enum`, `minimum`, `maximum`, `minLength`, `maxLength`, `minItems`, `maxItems`, `description`, `$ref`, `$defs`. Avoid composition/conditional keywords (`oneOf`, `anyOf`, `allOf`, etc.) until needed. Explicitly declare required fields and whether extra properties are permitted. A contract may declare shared types in a top-level `$defs`; any `query`, `body` or `response` schema refers to them as `$ref: "#/$defs/<Name>"` (tests compile each schema together with the contract `$defs`). Apart from `$defs`, the outer YAML envelope is not a JSON Schema document.

**Proposed query serialization:** scalar string, integer, number and boolean only; URL-encode values; booleans are `true`/`false`. Decode according to schema before validation; reject invalid conversions and ambiguous duplicate parameters. No nested objects or arrays initially. These details were proposed, not separately confirmed.

**Provisional binary extension:** the image viewer draft uses `binary: [image/png, image/jpeg, image/gif, image/webp]` instead of `response` for image bytes. It is an explicit exception to JSON, not a finalized general contract feature. Do not generalize it without agreement.

OpenAPI may later be generated from these contracts if useful. It is not a source-of-truth requirement. Application source generation is limited to optional composition from `app.yaml`; it does not use contracts as input and does not alter this rule.

## 5a. Dynamic commands

A component whose backend defines its command list at run time declares `dynamic_commands: true` in `contract.yaml`. Its standard endpoints are described in `js/dynamic-commands.yaml`:

- `GET /api/<component>/commands` returns `{base_index, messages}`; a message has `id`, `name`, optional `description` and `fields` (`name`, `type`, optional `optional` and `values`) and may carry application-specific attributes. Field type `boolean` is a boolean, `(u)int<bits>` and `float<bits>` are numbers, any other type is a string. `values` of an integer field are the labels of its values 0..N-1: the form shows them as a list (hidden for one value) and sends 0 by default.
- `POST /api/<component>/command` with body `{message: {id, <field>: <value>...}}` returns 200 with the command-specific JSON or an empty body; an unknown command or an invalid body is a 4xx error with the standard error object.

The frontend uses `js/dynamic-commands.js` (loading, sending, building a message from entered values) and the view block `js/dynamic-command-form.jsx`; the component template `_apps_template/_component_templates/example_commands` is a generic command list component (`initialParameters.component` names the API namespace). Tests use `dynamicCommandsClient()` and `expectErrorResponse()` from `js/testing.js`.

## 5b. Frontend-only applications

A frontend-only application calls `app_frontend()`, `app_test()` and `app_install()` without `app_backend()` (template `_apps_template/frontend`, Auto manifest `backend: external`); its backend is another running process serving the same origin in production. Its components have an external backend: `component.yaml` declares `backend: external` and the component has no `CMakeLists.txt`; `app_backend()` rejects such a component. `app_install()` installs only `share/<app>`. `app_test(ENVIRONMENT NAME=VALUE...)` registers the contract tests only when `APP_BASE_URL` names a running backend (`make test BASE_URL=...`); tests get it through `externalBase()`.

There is no frontend development server: the frontend distribution is always served by a backend over HTTP. An application with its own backend serves it from `runApp()`; the frontend of a frontend-only application is served by its external backend (a real service such as machina; in the templates `_apps_template/external_backend`, a plain cpp-httplib backend built on `runApp()`; a backend of its own can call `mountFrontend()`), from the build `dist/` or the installed `share/<app>`. Every application has the `app_frontend_watch` target (`make watch`): `vite build --watch` rebuilds the distribution after each frontend source change; reload the page.

## 6. Testing and validation

- Use Vitest in Node.js for backend black-box contract and behavioral tests. Tests must not import or depend on internal C++ implementation. They should remain usable against a Go implementation of the same API.
- Shared test infrastructure should handle HTTP requests, URL serialization, status checks, Ajv validation and process lifecycle. Validate successful request/response data against the declared schemas; test application behavior separately from schema validity.
- Include negative tests for invalid input, errors and forbidden operations. Do not prevent intentional invalid requests from reaching the server by always applying client-side validation in negative tests.
- Tests should support isolated temporary fixtures and a spawned local server; allow an external base URL where appropriate. Never run destructive tests against real user data.
- Initially automate schema validation in tests only. The backend must still validate untrusted input; manual C++ validation is acceptable. Production schema validation and frontend runtime validation are optional future improvements.
- Controller and view tests can use Vitest as needed; DOM tests require an appropriate DOM environment. Native C++ unit testing is not covered by Vitest and is not a current requirement.

## 7. Repository layout and build

```text
cpp/                        # framework C++ utilities
  CMakeLists.txt            # framework static library only
  app.cpp
  app.hpp
  model.cpp
  model.hpp
cmake/                       # CMake helpers used by independent applications
generator/                   # optional app.yaml generator
js/                         # shared JavaScript utilities and frontend building blocks
  app.jsx                   # renderApp(): backend check and rendering into #app
  shells/                   # pure layout components
    single-panel.jsx        # SinglePanel
    two-panels.jsx          # TwoPanels: left/right render functions active => content
  missing-component/        # substitute for an unavailable optional component (Controller = null)
  fixture.js
  http.js
  index.html
  style.css
  testing.js
  vite.config.mjs
  package.json              # shared npm dependencies
_apps_template/             # self-contained templates, built in place (see its README.md)
  Makefile                  # Make entry point of an applications directory
  manual/ auto/ frontend/   # Manual, Auto and frontend-only applications
  external_backend/         # a separate backend of the frontend-only template
  _component_templates/     # component root of the templates
    example_files/          # component with a C++ backend
    example_commands/       # component with an external backend
<applications-directory>/    # of a consumer project: its own copy of the Makefile
  Makefile
  <app>/CMakeLists.txt
  <app>/main.cpp             # Manual backend entry (Auto: _generated/main.cpp)
  <app>/main.jsx             # frontend entry, mandatory
  <app>/make_and_install     # calls the Makefile of its applications directory
<component-root>/            # explicitly supplied application-component roots
  <component>/CMakeLists.txt
info.md
README.md
```

The root CMake project exports `app_framework` and never selects or compiles an example. Each application is an independent CMake project, includes `cmake/App.cmake`, selects component targets and composes its own backend entry point. `APP_COMPONENTS_DIRECTORIES` explicitly supplies one or more component roots; the `Makefile` of the applications directory provides its default (`_apps_template/_component_templates` for the templates). Component CMake files own component sources, include paths and transitive dependencies. Reuse an existing JsonCpp target when available; otherwise locate the installed package. No second JSON library.

A Manual application lists optional components in `OPTIONAL_COMPONENTS` of both `app_backend()` and `app_frontend()`. An available one is built like a required one; `app_backend()` defines `APP_COMPONENT_<NAME>` as 1 for an available and 0 for a missing optional component, so `main.cpp` wraps its include and registration in `#if APP_COMPONENT_<NAME>`. A missing one is passed to the frontend as a missing component (see below). The application target includes every component directory and its parent component root, so `main.cpp` includes `<component>/model.hpp`.

The backend `main.cpp` defines the `HOST` (listening address: `127.0.0.1` loopback, `0.0.0.0` all interfaces) and default `PORT` constants and passes them to `runApp()`; the third positional CLI argument (`ROOT DIST PORT`) overrides the port. An Auto manifest declares them as `port` and optional `host` (default `127.0.0.1`).

`runApp()` prepares the backend to run as a service. In cpp-httplib an open connection occupies a pool thread, even an idle keep-alive one, and a browser opens up to six per origin. `runApp()` explicitly sets the pool size (32 threads), the queue limit (64) and the keep-alive timeout (5 s). The default queue is unlimited, so exhaustion looks like a silent hang; with the limit a connection beyond a full queue is closed at once (the client sees a network error, not 503). The pool wrapper (`LoggedThreadPool`) logs rejected connections and waits for a thread over 200 ms, at most one record of each kind per second with the number of suppressed ones. A connection stuck in a busy thread is not logged until the queue overflows. The frontend health request has a 3 s timeout and reports "Backend is not responding" separately from "Backend is unavailable". cpp-httplib is pinned to v0.28.0, the version of the repository root project (the framework `cpp/CMakeLists.txt` fetches the same tag when no `httplib::httplib` target exists, and `app.cpp` checks `CPPHTTPLIB_VERSION` at compile time), because the meaning of the `ThreadPool` arguments differs between versions: in 0.18–0.28 `ThreadPool(n, mqr)` is n threads with a queue limit, while in later versions the arguments are the base and maximum thread counts followed by the queue limit, so the same call silently produces an unlimited queue. `set_keep_alive_parking()` of newer versions is experimental and not used. `mountFrontend()` (also usable by a backend without `runApp()`) serves the distribution at `/` with HTTP caching: `index.html` and other unhashed files `no-cache`, hashed bundle files under `/assets/` `public, max-age=31536000, immutable`, `/api` responses `no-store`, unless a handler sets its own `Cache-Control`. A missing file is 404, never `index.html`. When an open page requests a bundle file of a replaced distribution (`vite:preloadError`), `renderApp()` offers a page reload and never reloads by itself. `app_test()` registers `<project>_server` (`js/server.test.js`) for every application with a backend.

`app_backend()`, `app_frontend()`, `app_test()` and `app_install()` are thin wrappers around standard CMake targets, custom commands, CTest and install rules. An application may use ordinary CMake commands alongside them. `app_frontend(TECHNOLOGY preact COMPONENTS ... [OPTIONAL_COMPONENTS ...] [MISSING_COMPONENTS ...] [TITLE ...])` requires the application `main.jsx` and stops configuration without it; `TITLE` (default: the project name) replaces the `index.html` title. For `index.html`, `vite.config.mjs` and `style.css` the standard Vite setup uses the explicitly supplied file first, then a same-named application file, then the framework file.

`main.jsx` imports through Vite aliases: `@app-framework/...` is the framework `js/` directory, `@components/<name>/...` is the directory of each component listed in `COMPONENTS`. A component listed in `MISSING_COMPONENTS` resolves to `missing-component`, so its `Controller` is `null` and `main.jsx` decides what to show instead. Complex layouts are intentionally not predesigned.

An Auto application invokes `app_generate(MANIFEST app.yaml OUTPUT _generated)`. The minimal manifest declares `backend`, `frontend`, `port` and `components`; the shell is selected in `main.jsx`, not in the manifest. Each component's `component.yaml` contains only composition data unavailable from its CMake target: the backend header/registration function and frontend controller/view files. The generator validates the supported stack and the presence of `main.jsx`, creates deterministic `main.cpp` and `app.cmake`, preserves unchanged files and removes stale generator-owned files; it never generates or changes `main.jsx`. An unavailable optional component is omitted from the backend and passed to `app_frontend()` as `MISSING_COMPONENTS`. CMake runs the generator during configuration and reconfigures after relevant manifest, component-description or generator changes. Generated `app.cmake` uses the same helpers as a Manual project.

From `base`:

```sh
cd apps-framework/js && npm ci
make -C <applications-directory> build APP=<app>
make -C <applications-directory> run APP=<app> ROOT=/path/to/files
make -C <applications-directory> test APP=<app>
make -C <applications-directory> install APP=<app>
make -C <applications-directory> watch APP=<app>
```

Every project with applications keeps its own copies of the `Makefile` and of the applications' `make_and_install` (see `_apps_template/README.md`); it does not call the `Makefile` of another project. Open `<applications-directory>/<app>` as the CMake project in CLion, using Unix Makefiles. Open `cpp` to work on the framework alone. Outputs are `BUILD_ROOT/<app>` of the `Makefile` (`APP_DIR` and `BUILD_DIR` select an application outside the applications directory); its frontend distribution is `dist/`. `make install` uses a configurable install prefix and link directory, and the installed executable locates resources relative to itself. Node.js is not required at runtime.

## 8. Reference components and scope

- `example_files` (component template): read-only directory listing inside the backend root and directory navigation.
- `example_commands` (component template): the dynamic command list of an external backend.
- The application selects components at configuration time and composes them in its `main.jsx`; the shell is a layout component, not a runtime plugin selector.
- Draft implementation choices: explicit filesystem root at launch; loopback server by default (`HOST`); relative paths. No file modification or deletion. These are template choices, not universal framework rules.
- Treat filesystem paths as untrusted. Enforce root containment, including symlinks; do not expose arbitrary files. The draft is not hardened against hostile users or concurrent filesystem changes. Do not expose it publicly without addressing those limitations.

## 9. Current draft versus target architecture

The shared test client currently implements GET only; POST/DELETE, empty 200 responses, generalized query decoding and error validation are architectural requirements or proposed extensions, not claims of completed support. The binary contract extension is provisional. There is no dependency lockfile yet. Optional source generation currently supports only the C++/Preact stack; frontend composition is always handwritten in `main.jsx`. Broader layout or component interaction rules require a concrete application need. See README for operational details. Verify build and tests before claiming success; report failures and limitations explicitly.

When evolving this repository, keep changes small, preserve component boundaries and the agreed HTTP conventions, and update contracts and independent tests together with API changes. Do not silently convert proposals in this document into permanent rules.

## 10. Mandatory source style

- In main.cpp, define main() first, after includes, constants, types, static variables and helper declarations (without bodies). In other .cpp files, put declarations first, primary functions/methods next and helper definitions last.
- All fields of classes and structs with methods end in an underscore (e.g. original_). Plain structs without methods are exempt.
- Never create overloaded functions or methods. Every function or method must have a unique name within its scope, regardless of parameter types, count, qualifiers or return type. Use descriptive distinct names. This applies to our code, not third-party APIs.
- Do not use std::cout or std::cerr in system code; use printf().
- Always wrap single-statement if/for/while bodies in braces.
- Use EXIT_SUCCESS and EXIT_FAILURE instead of numeric return codes when expressing process success or failure.
- Keep JS and JSX source expanded and readable, with four-space indentation.
