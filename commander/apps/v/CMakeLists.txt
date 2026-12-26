cmake_minimum_required(VERSION 3.20)
project(v LANGUAGES CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../../apps-framework/cmake/App.cmake)

list(APPEND APP_COMPONENTS_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/../../../../vision/dataset")

app_backend(
    TECHNOLOGY cpp
    ENTRY main.cpp
    COMPONENTS files viewer
    OPTIONAL_COMPONENTS detection_range
)
app_frontend(
    TECHNOLOGY preact
    COMPONENTS files viewer
    OPTIONAL_COMPONENTS detection_range
)
app_test()
app_install()
