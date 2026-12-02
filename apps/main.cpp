#include "model.hpp"
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <stdexcept>
#if defined(COMPONENT_files)
#include "../apps-components/files/model.hpp"
#elif defined(COMPONENT_images)
#include "../apps-components/images/model.hpp"
#endif

static constexpr int kDefaultPort = 8080;

static const char* componentName();
static fs::path executablePathFromInvocation(const char* executablePath);
static fs::path defaultAssetDirectory(const char* executablePath);

int main(int argc, char** argv) {
    try {
        fs::path root;
        fs::path assets;
        int port = kDefaultPort;
        if (argc == 1) {
            root = fs::current_path();
            assets = defaultAssetDirectory(argv[0]);
        } else if (argc >= 3) {
            root = fs::canonical(argv[1]);
            assets = argv[2];
            if (argc > 3) {
                port = std::stoi(argv[3]);
            }
        } else {
            printf("ERROR: expected either no arguments or ROOT DIST [PORT]\n");
            return EXIT_FAILURE;
        }
        httplib::Server server;
        server.set_default_headers({{"Cache-Control", "no-store"}});
#if defined(COMPONENT_files)
        register_files(server, root);
#elif defined(COMPONENT_images)
        register_images(server, root);
#endif
        if (!server.set_mount_point("/", assets.string())) {
            printf("ERROR: cannot mount frontend assets: %s\n", assets.c_str());
            return EXIT_FAILURE;
        }
        printf("http://127.0.0.1:%d\n", port);
        return server.listen("127.0.0.1", port) ? EXIT_SUCCESS : EXIT_FAILURE;
    } catch (const std::exception& e) {
        printf("ERROR: %s\n", e.what());
        return EXIT_FAILURE;
    }
}

static const char* componentName() {
#if defined(COMPONENT_files)
    return "files";
#elif defined(COMPONENT_images)
    return "images";
#endif
}

static fs::path defaultAssetDirectory(const char* executablePath) {
    auto executable = executablePathFromInvocation(executablePath);
    auto buildDirectory = executable.parent_path().parent_path().parent_path();
    return buildDirectory / "apps-dist" / componentName();
}

static fs::path executablePathFromInvocation(const char* executablePath) {
    fs::path invocation(executablePath);
    if (invocation.has_parent_path()) {
        return fs::canonical(invocation);
    }
    const char* pathEnvironment = std::getenv("PATH");
    if (pathEnvironment == nullptr) {
        throw std::runtime_error("PATH is not set");
    }
    std::string directories(pathEnvironment);
    size_t directoryStart = 0;
    while (directoryStart <= directories.size()) {
        size_t directoryEnd = directories.find(':', directoryStart);
        auto directory = directories.substr(directoryStart, directoryEnd - directoryStart);
        auto candidate = fs::path(directory.empty() ? "." : directory) / invocation;
        if (fs::exists(candidate)) {
            return fs::canonical(candidate);
        }
        if (directoryEnd == std::string::npos) {
            break;
        }
        directoryStart = directoryEnd + 1;
    }
    throw std::runtime_error("Cannot locate executable in PATH");
}
