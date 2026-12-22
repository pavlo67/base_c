cmake_minimum_required(VERSION 3.20)
project(example_frontend NONE)

include(../../apps-framework/cmake/App.cmake)

# frontend-only application: its backend is another running process (APP_BACKEND_TARGET, APP_BASE_URL)
app_frontend(
    TECHNOLOGY preact
    COMPONENTS commands
)
app_test(ENVIRONMENT APP_API_COMPONENT=example)
app_install()
