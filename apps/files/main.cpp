#include "../../apps-framework/cpp/app.hpp"
#include "../../apps-components/files/model.hpp"

static void registerFilesRoutes(httplib::Server& server, const fs::path& root);

int main(int argc, char** argv) {
    return runApp(argc, argv, "files", registerFilesRoutes);
}

static void registerFilesRoutes(httplib::Server& server, const fs::path& root) {
    register_files(server, root);
}
