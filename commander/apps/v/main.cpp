#include "files/model.hpp"
#include "viewer/model.hpp"
#if APP_COMPONENT_DETECTION_RANGE
    #include "detection_range/model.hpp"
#endif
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
    #if APP_COMPONENT_DETECTION_RANGE
        register_detection_range(server, root);
    #endif
}
