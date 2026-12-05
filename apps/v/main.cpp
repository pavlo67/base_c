#include "../../apps-components/files/model.hpp"
#include "../../apps-components/viewer/model.hpp"
#include "../../apps-framework/cpp/app.hpp"

#include <httplib.h>

static void registerVRoutes(httplib::Server& server, const fs::path& root);

int main(int argc, char** argv) {
    return runApp(argc, argv, "v", registerVRoutes);
}

static void registerVRoutes(httplib::Server& server, const fs::path& root) {
    register_files(server, root);
    register_viewer(server, root);
}
