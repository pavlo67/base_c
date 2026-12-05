app_backend(
    TECHNOLOGY cpp
    ENTRY "${CMAKE_CURRENT_LIST_DIR}/main.cpp"
    COMPONENTS viewer
)
app_frontend(
    TECHNOLOGY preact
    COMPONENTS viewer
    SHELL single-panel
)
app_test()
app_install()
