cmake_minimum_required(VERSION 3.20)
project(frontend NONE)

# the framework: adjust the relative path when the application is copied to another applications directory
include(${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/App.cmake)

# frontend-only application: its backend is another running process that serves dist/ (here ../external_backend);
# the contract tests run against it when APP_BASE_URL is set
app_frontend(
    TECHNOLOGY preact
    COMPONENTS example_commands
)
app_test(ENVIRONMENT APP_API_COMPONENT=example)
app_install()
