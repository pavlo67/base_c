#pragma once
#include "../../../apps-framework/cpp/model.hpp"
void register_file_operations(httplib::Server& server, const fs::path& root);
