# Framework draft

See [info.md](info.md) for architecture and coding conventions.

Requirements: C++17 compiler, CMake, GNU Make, Node.js/npm, JsonCpp development package (e.g. `libjsoncpp-dev` on Debian). cpp-httplib is reused if available as a CMake target/package; otherwise CMake fetches it. Existing JsonCpp CMake targets are reused.

```sh
cd js && npm install
make -C ../apps build COMPONENT=files
make -C ../apps run COMPONENT=files ROOT=/absolute/path
# Open http://127.0.0.1:8080
make -C ../apps test COMPONENT=files
```

Replace `files` with `images` for the other viewer. `PORT` defaults to 8080. The root is read-only and the server binds to loopback. Use absolute ROOT paths because Make runs in `../apps`. Do not expose this draft publicly.

Framework-only build: `cmake -S cpp -B build -G 'Unix Makefiles' && cmake --build build`.

CLion: open `../apps` for the examples, with `-DCOMPONENT=files` or `-DCOMPONENT=images`; open `cpp` for the framework alone.

Tests use fixed local ports 18081/18082 and temporary files. The shared test client currently supports GET only. No dependency lockfile yet. Full builds/tests require external dependencies; see delivery notes.
