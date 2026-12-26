find_package(OpenCV REQUIRED COMPONENTS imgcodecs)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LZ4 REQUIRED IMPORTED_TARGET liblz4)

add_library(app_component_viewer STATIC model.cpp)
target_include_directories(app_component_viewer PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(app_component_viewer PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../..")
target_link_libraries(app_component_viewer PUBLIC app_framework ${OpenCV_LIBS} PkgConfig::LZ4)
