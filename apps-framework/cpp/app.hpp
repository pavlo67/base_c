#pragma once

#include "model.hpp"

#include <string>
#include <vector>

using AppRouteRegistrar = void (*)(httplib::Server& server, const fs::path& root);

struct AppStartupParameter {
    std::string name;
    std::string value;
};

// host: the listening address (the application HOST constant: "127.0.0.1" — loopback, "0.0.0.0" — all interfaces);
// defaultPort: the application default; the third positional CLI argument (ROOT DIST PORT) overrides it
int runApp(int argc, char** argv, const char* appName, const char* host, int defaultPort, AppRouteRegistrar registerRoutes);
int runAppWithStartupParameters(int argc, char** argv, const char* appName, const char* host, int defaultPort,
    AppRouteRegistrar registerRoutes, const std::vector<AppStartupParameter>& startupParameters);

// Serves the frontend distribution directory at "/": index.html and other unhashed files are revalidated (no-cache),
// hashed bundle files (/assets/) are immutable, /api responses are not stored (no-store); a missing file is 404,
// never index.html. Also usable by a backend that does not call runApp().
bool mountFrontend(httplib::Server& server, const fs::path& distribution);
