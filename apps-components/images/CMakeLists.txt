add_library(app_component_images STATIC model.cpp)
target_include_directories(app_component_images PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(app_component_images PUBLIC app_framework)
