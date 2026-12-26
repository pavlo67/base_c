# lib_server_http --------------------------------------------------------------------

add_library(lib_server_http
        server/cpp-httplib/http.cpp
        server/server.cpp
)
target_link_libraries(lib_server_http PUBLIC httplib::httplib Threads::Threads)
target_include_directories(lib_server_http PUBLIC ${CMAKE_SOURCE_DIR})

# server_http_test -------------------------------------------------------------------

add_executable(server_http_test
        server/cpp-httplib/http_test.cpp
        server/server.cpp
)
set_target_properties(server_http_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<1:${BIN_BASE_DIR}/_test>")
target_link_libraries(server_http_test PRIVATE lib_server_http GTest::gtest_main)
add_test(NAME http_test COMMAND server_http_test)

# lib_server_http_mngs ---------------------------------------------------------------

add_library(lib_server_http_mngs
        strlib.cpp
        server/mongoose/component_state_server_http.cpp
        server/mongoose/mngs.cpp
        server/mongoose/mngs_client.cpp
        server/server.cpp
)
if(TARGET yaml-cpp::yaml-cpp)
    target_link_libraries(lib_server_http_mngs PUBLIC mongoose Threads::Threads yaml-cpp::yaml-cpp)
else()
    target_link_libraries(lib_server_http_mngs PUBLIC mongoose Threads::Threads yaml-cpp)
endif()
target_include_directories(lib_server_http_mngs PUBLIC ${CMAKE_SOURCE_DIR})

# server_http_mngs_test --------------------------------------------------------------

add_executable(server_http_mngs_test
        server/mongoose/mngs_test.cpp
        components/components.cpp
        config/config.cpp
        filelib.cpp
        server/server.cpp
)
set_target_properties(server_http_mngs_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<1:${BIN_BASE_DIR}/_test>")
target_link_libraries(server_http_mngs_test PRIVATE lib_server_http_mngs GTest::gtest_main)
if(TARGET yaml-cpp::yaml-cpp)
    target_link_libraries(server_http_mngs_test PRIVATE yaml-cpp::yaml-cpp)
else()
    target_link_libraries(server_http_mngs_test PRIVATE yaml-cpp)
endif()
add_test(NAME server_http_mngs_test COMMAND server_http_mngs_test)

# joiner_test ------------------------------------------------------------------------

add_executable(joiner_test
        joiner/joiner_test.cpp
)

set_target_properties(joiner_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<1:${BIN_BASE_DIR}/_test>")
target_link_libraries(joiner_test PRIVATE GTest::gtest_main)
add_test(NAME joiner_test COMMAND joiner_test)

#include(GoogleTest)
#gtest_discover_tests(joiner_test)

# lib_commands, lib_commands_generator ------------------------------------------------

if(TARGET JsonCpp::JsonCpp)
    set(BASE_JSONCPP_TARGET JsonCpp::JsonCpp)
else()
    set(BASE_JSONCPP_TARGET jsoncpp_lib)
endif()

add_library(lib_commands
        commands/commands_contract.cpp
        commands/commands_parse.cpp
)
target_link_libraries(lib_commands PUBLIC ${BASE_JSONCPP_TARGET})
target_include_directories(lib_commands PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)

add_library(lib_commands_generator
        commands/generator/commands_generator.cpp
        cpp/cpp.cpp
)
target_link_libraries(lib_commands_generator PUBLIC ${BASE_JSONCPP_TARGET})
target_include_directories(lib_commands_generator PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)

add_executable(commands_generator_test commands/generator/commands_generator_test.cpp)
target_link_libraries(commands_generator_test PRIVATE lib_commands_generator GTest::gtest_main)
set_target_properties(commands_generator_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<1:${BIN_BASE_DIR}/_test>")
add_test(NAME commands_generator_test COMMAND commands_generator_test)
set_tests_properties(commands_generator_test PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")

# lib_http_interface, lib_http_interface_generator ------------------------------------

add_library(lib_http_interface
        http_interface/http_interface.cpp
)
target_link_libraries(lib_http_interface PUBLIC lib_server_http_mngs ${BASE_JSONCPP_TARGET})
target_include_directories(lib_http_interface PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)

add_library(lib_http_interface_generator
        http_interface/generator/http_interface_generator.cpp
)
if(TARGET yaml-cpp::yaml-cpp)
    target_link_libraries(lib_http_interface_generator PUBLIC yaml-cpp::yaml-cpp)
else()
    target_link_libraries(lib_http_interface_generator PUBLIC yaml-cpp)
endif()
target_include_directories(lib_http_interface_generator PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)

# lib_storage: SQLite, BLAKE3, UUID v7, file stat and volumes ------------------------

add_library(lib_storage
        filelib.cpp
        hashlib.cpp
        pathlib.cpp
        sqlitelib.cpp
        strlib.cpp
        uuidlib.cpp
        volumelib.cpp
)
target_link_libraries(lib_storage PUBLIC ${BASE_SQLITE3_TARGET} blake3)
target_include_directories(lib_storage PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)

add_executable(storage_lib_test storage_lib_test.cpp)
target_link_libraries(storage_lib_test PRIVATE lib_storage GTest::gtest_main)
set_target_properties(storage_lib_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<1:${BIN_BASE_DIR}/_test>")
add_test(NAME storage_lib_test COMMAND storage_lib_test)
