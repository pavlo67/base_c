cmake_minimum_required(VERSION 3.20)
project(manual LANGUAGES CXX)

# the framework: adjust the relative path when the application is copied to another applications directory
include(${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/App.cmake)

app_backend(
    TECHNOLOGY cpp
    ENTRY main.cpp
    COMPONENTS example_files
)
app_frontend(
    TECHNOLOGY preact
    COMPONENTS example_files
)
app_test()
app_install()
