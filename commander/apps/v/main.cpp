#include "files/model.hpp"
#include "viewer/model.hpp"
#include "file_operations/model.hpp"
#include "app.hpp"

#include <httplib.h>

static constexpr const char* HOST = "127.0.0.1";
static constexpr int PORT = 8080;

static void registerVRoutes(httplib::Server& server, const fs::path& root);

int main(int argc, char** argv) {
    return runApp(argc, argv, "v", HOST, PORT, registerVRoutes);
}

static void registerVRoutes(httplib::Server& server, const fs::path& root) {
    register_files(server, root);
    register_viewer(server, root);
    register_file_operations(server, root);
}
