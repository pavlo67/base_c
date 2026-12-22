#pragma once

#include "model.hpp"

#include <string>
#include <vector>

using AppRouteRegistrar = void (*)(httplib::Server& server, const fs::path& root);

struct AppStartupParameter {
    std::string name;
    std::string value;
};

// defaultPort: the application default; the third positional CLI argument (ROOT DIST PORT) overrides it
int runApp(int argc, char** argv, const char* appName, int defaultPort, AppRouteRegistrar registerRoutes);
int runAppWithStartupParameters(int argc, char** argv, const char* appName, int defaultPort, AppRouteRegistrar registerRoutes,
    const std::vector<AppStartupParameter>& startupParameters);
