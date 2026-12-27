cmake_minimum_required(VERSION 3.20)
project(v LANGUAGES CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../../apps-framework/cmake/App.cmake)

app_backend(
    TECHNOLOGY cpp
    ENTRY main.cpp
    COMPONENTS files viewer file_operations
)
app_frontend(
    TECHNOLOGY preact
    COMPONENTS files viewer file_operations
)
app_test()
app_install()
