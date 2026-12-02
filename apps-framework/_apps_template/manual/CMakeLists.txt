cmake_minimum_required(VERSION 3.20)
project(example_manual LANGUAGES CXX)

include(../../apps-framework/cmake/App.cmake)

app_backend(
    TECHNOLOGY cpp
    ENTRY main.cpp
    COMPONENTS files
)
app_frontend(
    TECHNOLOGY preact
    COMPONENTS files
    SHELL single-panel
)
app_test()
app_install()
