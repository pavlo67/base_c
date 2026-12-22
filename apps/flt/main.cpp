#include "../../apps-components/transfer/model.hpp"
#include "../../apps-components/viewer/model.hpp"
#include "../../apps-framework/cpp/app.hpp"
#include "../../defines_base.h"

#include <httplib.h>

#include <cstdio>
#include <ctime>
#include <stdexcept>
#include <string>

static constexpr int PORT = 8080;

static std::string offDirectoryName;

static void registerFltRoutes(httplib::Server& server, const fs::path& root);
static std::string timestampedOffDirectoryName();

int main(int argc, char** argv) {
    offDirectoryName = timestampedOffDirectoryName();
    return runAppWithStartupParameters(argc, argv, "flt", PORT, registerFltRoutes, {{"offDirectory", offDirectoryName}});
}

static void registerFltRoutes(httplib::Server& server, const fs::path& root) {
    const fs::path offDirectory = root / offDirectoryName;
    std::error_code createError;
    if (!fs::create_directory(offDirectory, createError) || createError) {
        printf("[registerFltRoutes()] ERROR: cannot create %s: %s\n", offDirectory.c_str(),
            createError ? createError.message().c_str() : "already exists");
        throw std::runtime_error("off directory is unavailable");
    }
    register_viewer(server, root);
    register_transfer(server, root);
    server.Get("/api/flt/state", [root, offDirectory](const auto&, auto& response) {
        Json::Value result(Json::objectValue);
        result["directory"] = root.generic_string();
        result["offDirectory"] = offDirectory.generic_string();
        reply(response, result);
    });
}

static std::string timestampedOffDirectoryName() {
    const std::time_t now = std::time(nullptr);
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y_%m_%d_%H_%M_%S", std::localtime(&now));
    return std::string(OFF_DIRECTORY_PREFIX) + buffer;
}
