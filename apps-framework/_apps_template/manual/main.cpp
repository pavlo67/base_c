#include "../../apps-framework/cpp/app.hpp"
#include <httplib.h>
#include "model.hpp"

static void registerExampleRoutes(httplib::Server& server, const fs::path& root);

int main(int argc, char** argv) {
    return runApp(argc, argv, "example_manual", registerExampleRoutes);
}

static void registerExampleRoutes(httplib::Server& server, const fs::path& root) {
    register_files(server, root);
}
