cmake_minimum_required(VERSION 3.20)
project(external_backend LANGUAGES CXX)

# A simple separate backend of the frontend-only application ../frontend: it serves the frontend distribution and
# the dynamic commands of the API component "example". It uses the framework C++ library, not app_backend().
get_filename_component(EXTERNAL_BACKEND_FRAMEWORK_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
# the default: the build directory of ../frontend next to this one (the layout of ../Makefile)
set(EXTERNAL_BACKEND_FRONTEND_DIST "${CMAKE_BINARY_DIR}/../frontend/dist" CACHE PATH
    "The served frontend distribution when the backend starts without arguments")

add_subdirectory("${EXTERNAL_BACKEND_FRAMEWORK_DIRECTORY}/cpp" "${CMAKE_BINARY_DIR}/app_framework")
target_compile_definitions(app_framework PRIVATE APP_FRONTEND_BUILD_DIRECTORY="${EXTERNAL_BACKEND_FRONTEND_DIST}")
add_executable(external_backend main.cpp)
target_link_libraries(external_backend PRIVATE app_framework)
