app_backend(
    TECHNOLOGY cpp
    ENTRY "${CMAKE_CURRENT_LIST_DIR}/main.cpp"
    COMPONENTS images
)
app_frontend(
    TECHNOLOGY preact
    COMPONENTS images
    SHELL single-panel
)
app_test()
app_install()
