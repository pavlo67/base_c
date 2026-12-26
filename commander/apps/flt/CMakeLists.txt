cmake_minimum_required(VERSION 3.20)
project(flt LANGUAGES CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../../apps-framework/cmake/App.cmake)

app_backend(
    TECHNOLOGY cpp
    ENTRY main.cpp
    COMPONENTS viewer transfer
)
app_frontend(
    TECHNOLOGY preact
    COMPONENTS viewer transfer
)
app_test()
app_install()
