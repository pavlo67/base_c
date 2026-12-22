#include "app.hpp"

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <stdexcept>

static constexpr const char* HEALTH_PATH = "/api/health";

static fs::path executablePathFromInvocation(const char* executablePath);
static fs::path defaultAssetDirectory(const char* executablePath, const char* appName);

int runApp(int argc, char** argv, const char* appName, int defaultPort, AppRouteRegistrar registerRoutes) {
    return runAppWithStartupParameters(argc, argv, appName, defaultPort, registerRoutes, {});
}

int runAppWithStartupParameters(int argc, char** argv, const char* appName, int defaultPort, AppRouteRegistrar registerRoutes,
        const std::vector<AppStartupParameter>& startupParameters) {
    try {
        fs::path root;
        fs::path assets;
        int port = defaultPort;
        if (argc == 1) {
            root = fs::current_path();
            assets = defaultAssetDirectory(argv[0], appName);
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
        server.Get(HEALTH_PATH, [](const httplib::Request&, httplib::Response&) {});
        registerRoutes(server, root);
        if (!server.set_mount_point("/", assets.string())) {
            printf("ERROR: cannot mount frontend assets: %s\n", assets.c_str());
            return EXIT_FAILURE;
        }
        printf("START:\n");
        for (const AppStartupParameter& parameter : startupParameters) {
            printf("\t%s=%s\n", parameter.name.c_str(), parameter.value.c_str());
        }
        printf("\tapp=%s\n\troot=%s\n\tassets=%s\n\tport=%d\n\n", appName, root.c_str(), assets.c_str(), port);
        printf("http://127.0.0.1:%d\n", port);
        return server.listen("127.0.0.1", port) ? EXIT_SUCCESS : EXIT_FAILURE;
    } catch (const std::exception& error) {
        printf("ERROR: %s\n", error.what());
        return EXIT_FAILURE;
    }
}

static fs::path defaultAssetDirectory(const char* executablePath, const char* appName) {
    auto executable = executablePathFromInvocation(executablePath);
    auto installedAssets = executable.parent_path().parent_path() / "share" / appName;
    if (fs::is_directory(installedAssets)) {
        return installedAssets;
    }
    return APP_FRONTEND_BUILD_DIRECTORY;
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
