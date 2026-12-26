add_library(app_component_files STATIC
    model.cpp
    ../../../lib/references/references.cpp
)
target_include_directories(app_component_files PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(app_component_files PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../..")
target_link_libraries(app_component_files PUBLIC app_framework)
