#include "app.hpp"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <string_view>

// LoggedThreadPool relies on ThreadPool(threads, queueLimit) of this version; the arguments differ between versions
static_assert(std::string_view(CPPHTTPLIB_VERSION) == "0.28.0", "cpp-httplib 0.28.0 is required (info.md, section 7)");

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
// connections waiting for a free thread; when the queue is full, the server closes a new connection at once
static constexpr size_t QUEUE_LIMIT = 64;
static constexpr time_t KEEP_ALIVE_TIMEOUT_S = 5;
static constexpr long long WAIT_LOG_THRESHOLD_MS = 200;
// at most one log record of each kind per interval; the next record reports the suppressed ones
static constexpr long long POOL_LOG_INTERVAL_MS = 1000;

struct PoolLogLimit {
    std::chrono::steady_clock::time_point last;
    size_t suppressed = 0;
};

// httplib::ThreadPool with a bounded queue that logs rejected connections and long waits for a free thread
class LoggedThreadPool final : public httplib::TaskQueue {
public:
    LoggedThreadPool(size_t threads, size_t queueLimit);
    bool enqueue(std::function<void()> fn) override;
    void shutdown() override;

private:
    bool logAllowed(PoolLogLimit& limit, size_t& suppressed);

    httplib::ThreadPool pool_;
    size_t threads_;
    size_t queueLimit_;
    std::atomic<size_t> busy_{0};
    std::mutex logMutex_;
    PoolLogLimit waitLog_;
    PoolLogLimit rejectLog_;
};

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
        server.new_task_queue = [] { return new LoggedThreadPool(THREAD_COUNT, QUEUE_LIMIT); };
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
        printf("\tapp=%s\n\troot=%s\n\tassets=%s\n\thost=%s\n\tport=%d\n\tthreads=%zu\n\tqueueLimit=%zu\n\tkeepAliveTimeout=%llds\n\n",
            appName, root.c_str(), assets.c_str(), host, port, THREAD_COUNT, QUEUE_LIMIT,
            static_cast<long long>(KEEP_ALIVE_TIMEOUT_S));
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

LoggedThreadPool::LoggedThreadPool(size_t threads, size_t queueLimit)
        : pool_(threads, queueLimit), threads_(threads), queueLimit_(queueLimit) {}

bool LoggedThreadPool::enqueue(std::function<void()> fn) {
    const auto queued = std::chrono::steady_clock::now();
    const bool accepted = pool_.enqueue([this, queued, fn = std::move(fn)] {
        const long long waitedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - queued).count();
        const size_t busy = ++busy_;
        size_t suppressed = 0;
        if (waitedMs > WAIT_LOG_THRESHOLD_MS && logAllowed(waitLog_, suppressed)) {
            printf("[LoggedThreadPool.enqueue()] connection waited %lld ms for a thread, busy %zu/%zu, suppressed %zu\n",
                waitedMs, busy, threads_, suppressed);
            fflush(stdout);
        }
        fn();
        --busy_;
    });
    size_t suppressed = 0;
    if (!accepted && logAllowed(rejectLog_, suppressed)) {
        printf("[LoggedThreadPool.enqueue()] ERROR: connection rejected, queue full (%zu), busy %zu/%zu, suppressed %zu\n",
            queueLimit_, busy_.load(), threads_, suppressed);
        fflush(stdout);
    }
    return accepted;
}

void LoggedThreadPool::shutdown() {
    pool_.shutdown();
}

bool LoggedThreadPool::logAllowed(PoolLogLimit& limit, size_t& suppressed) {
    const auto now = std::chrono::steady_clock::now();
    std::lock_guard<std::mutex> lock(logMutex_);
    if (limit.last != std::chrono::steady_clock::time_point{}
            && now - limit.last < std::chrono::milliseconds(POOL_LOG_INTERVAL_MS)) {
        ++limit.suppressed;
        return false;
    }
    limit.last = now;
    suppressed = limit.suppressed;
    limit.suppressed = 0;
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
