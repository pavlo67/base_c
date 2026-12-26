#include "example_files/model.hpp"
#include "app.hpp"

#include <httplib.h>

static constexpr const char* HOST = "127.0.0.1";
static constexpr int PORT = 8080;

static void registerManualRoutes(httplib::Server& server, const fs::path& root);

int main(int argc, char** argv) {
    return runApp(argc, argv, "manual", HOST, PORT, registerManualRoutes);
}

static void registerManualRoutes(httplib::Server& server, const fs::path& root) {
    register_example_files(server, root);
}
