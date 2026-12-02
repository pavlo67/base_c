#include "../../../apps-components/images/model.hpp"
#include "../../../apps-framework/cpp/app.hpp"
#include <httplib.h>

static void registerGeneratedRoutes(httplib::Server& server, const fs::path& root);

int main(int argc, char** argv) {
    return runApp(argc, argv, "images", registerGeneratedRoutes);
}

static void registerGeneratedRoutes(httplib::Server& server, const fs::path& root) {
    register_images(server, root);
}
