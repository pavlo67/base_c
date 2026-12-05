cmake_minimum_required(VERSION 3.20)
project(viewer LANGUAGES CXX)

include(../../apps-framework/cmake/App.cmake)
include(../../apps-framework/cmake/Generate.cmake)

app_generate(
    MANIFEST app.yaml
    OUTPUT _generated
)
include(_generated/app.cmake)
