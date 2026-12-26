add_library(app_component_transfer STATIC model.cpp)
target_include_directories(app_component_transfer PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(app_component_transfer PUBLIC app_framework)
