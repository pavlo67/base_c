#pragma once

#include "model.hpp"

#include <string>
#include <vector>

using AppRouteRegistrar = void (*)(httplib::Server& server, const fs::path& root);

struct AppStartupParameter {
    std::string name;
    std::string value;
};

int runApp(int argc, char** argv, const char* appName, AppRouteRegistrar registerRoutes);
int runAppWithStartupParameters(int argc, char** argv, const char* appName, AppRouteRegistrar registerRoutes,
    const std::vector<AppStartupParameter>& startupParameters);
