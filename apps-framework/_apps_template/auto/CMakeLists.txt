cmake_minimum_required(VERSION 3.20)
project(auto LANGUAGES CXX)

# the framework: adjust the relative paths when the application is copied to another applications directory
include(${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/App.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/Generate.cmake)

app_generate(
    MANIFEST app.yaml
    OUTPUT _generated
)
include(_generated/app.cmake)
