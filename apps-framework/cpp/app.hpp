#pragma once

#include "model.hpp"

using AppRouteRegistrar = void (*)(httplib::Server& server, const fs::path& root);

int runApp(int argc, char** argv, const char* appName, AppRouteRegistrar registerRoutes);
