cmake_minimum_required(VERSION 3.20)
project(v LANGUAGES CXX)

include(../../apps-framework/cmake/App.cmake)

app_backend(
    TECHNOLOGY cpp
    ENTRY main.cpp
    COMPONENTS files viewer
)
app_frontend(
    TECHNOLOGY preact
    COMPONENTS files viewer
    SHELL two-panels
)
app_test()
app_install()
