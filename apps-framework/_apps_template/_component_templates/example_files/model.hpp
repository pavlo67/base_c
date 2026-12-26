#pragma once
// the framework header: adjust the relative path when the component is copied to another component root
#include "../../../cpp/model.hpp"

// GET /api/example_files/list: the directory listing inside root
void register_example_files(httplib::Server& server, const fs::path& root);
