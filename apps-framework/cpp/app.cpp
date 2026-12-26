#include "app.hpp"

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <stdexcept>

static constexpr const char* HEALTH_PATH = "/api/health";
static constexpr const char* API_PREFIX = "/api/";
// Vite puts the content-hashed bundle files into /assets/
static constexpr const char* HASHED_ASSETS_PREFIX = "/assets/";
static constexpr const char* CACHE_CONTROL = "Cache-Control";
static constexpr const char* API_CACHE_CONTROL = "no-store";
static constexpr const char* HASHED_ASSETS_CACHE_CONTROL = "public, max-age=31536000, immutable";
static constexpr const char* FRONTEND_CACHE_CONTROL = "no-cache";
// an open connection, even an idle keep-alive one, occupies a pool thread; a browser opens up to 6 per origin
static constexpr size_t THREAD_COUNT = 32;
static constexpr time_t KEEP_ALIVE_TIMEOUT_S = 5;

static fs::path executablePathFromInvocation(const char* executablePath);
static fs::path defaultAssetDirectory(const char* executablePath, const char* appName);

int runApp(int argc, char** argv, const char* appName, const char* host, int defaultPort, AppRouteRegistrar registerRoutes) {
    return runAppWithStartupParameters(argc, argv, appName, host, defaultPort, registerRoutes, {});
}

int runAppWithStartupParameters(int argc, char** argv, const char* appName, const char* host, int defaultPort,
        AppRouteRegistrar registerRoutes, const std::vector<AppStartupParameter>& startupParameters) {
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
        server.new_task_queue = [] { return new httplib::ThreadPool(THREAD_COUNT); };
        server.set_keep_alive_timeout(KEEP_ALIVE_TIMEOUT_S);
        server.Get(HEALTH_PATH, [](const httplib::Request&, httplib::Response&) {});
        registerRoutes(server, root);
        if (!mountFrontend(server, assets)) {
            return EXIT_FAILURE;
        }
        printf("START:\n");
        for (const AppStartupParameter& parameter : startupParameters) {
            printf("\t%s=%s\n", parameter.name.c_str(), parameter.value.c_str());
        }
        printf("\tapp=%s\n\troot=%s\n\tassets=%s\n\thost=%s\n\tport=%d\n\tthreads=%zu\n\tkeepAliveTimeout=%llds\n\n",
            appName, root.c_str(), assets.c_str(), host, port, THREAD_COUNT, static_cast<long long>(KEEP_ALIVE_TIMEOUT_S));
        printf("http://%s:%d\n", host, port);
        if (!server.listen(host, port)) {
            printf("[runAppWithStartupParameters()] ERROR: cannot listen on %s:%d\n", host, port);
            return EXIT_FAILURE;
        }
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        printf("ERROR: %s\n", error.what());
        return EXIT_FAILURE;
    }
}

bool mountFrontend(httplib::Server& server, const fs::path& distribution) {
    if (!server.set_mount_point("/", distribution.string())) {
        printf("[mountFrontend()] ERROR: cannot mount frontend distribution: %s\n", distribution.c_str());
        return false;
    }
    // runs for every response, after its handler: a handler may set its own Cache-Control
    server.set_post_routing_handler([](const httplib::Request& request, httplib::Response& response) {
        if (response.has_header(CACHE_CONTROL)) {
            return;
        }
        if (request.path.rfind(API_PREFIX, 0) == 0) {
            response.set_header(CACHE_CONTROL, API_CACHE_CONTROL);
        } else if (request.path.rfind(HASHED_ASSETS_PREFIX, 0) == 0 && response.status == 200) {
            response.set_header(CACHE_CONTROL, HASHED_ASSETS_CACHE_CONTROL);
        } else {
            response.set_header(CACHE_CONTROL, FRONTEND_CACHE_CONTROL);
        }
    });
    return true;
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
