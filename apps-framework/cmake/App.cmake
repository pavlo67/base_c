include_guard(GLOBAL)
enable_testing()

get_filename_component(APP_FRAMEWORK_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
get_filename_component(APP_COMPONENTS_DIRECTORY "${APP_FRAMEWORK_DIRECTORY}/../apps-components" ABSOLUTE)

function(app_backend)
    cmake_parse_arguments(APP "" "TECHNOLOGY;ENTRY" "COMPONENTS" ${ARGN})
    if(NOT APP_TECHNOLOGY STREQUAL "cpp")
        message(FATAL_ERROR "app_backend ERROR: unsupported backend technology: ${APP_TECHNOLOGY}")
    endif()
    if(NOT APP_ENTRY OR NOT APP_COMPONENTS)
        message(FATAL_ERROR "app_backend ERROR: ENTRY and COMPONENTS are required")
    endif()
    if(NOT TARGET app_framework)
        add_subdirectory("${APP_FRAMEWORK_DIRECTORY}/cpp" "${CMAKE_BINARY_DIR}/app_framework")
    endif()
    foreach(component IN LISTS APP_COMPONENTS)
        if(NOT EXISTS "${APP_COMPONENTS_DIRECTORY}/${component}/CMakeLists.txt")
            message(FATAL_ERROR "app_backend ERROR: unknown component: ${component}")
        endif()
        if(NOT TARGET app_component_${component})
            add_subdirectory("${APP_COMPONENTS_DIRECTORY}/${component}" "${CMAKE_BINARY_DIR}/components/${component}")
        endif()
    endforeach()
    set(appTarget "app_${PROJECT_NAME}")
    add_executable(${appTarget} "${APP_ENTRY}")
    target_link_libraries(${appTarget} PRIVATE app_framework)
    foreach(component IN LISTS APP_COMPONENTS)
        target_link_libraries(${appTarget} PRIVATE "app_component_${component}")
    endforeach()
    set_property(GLOBAL PROPERTY APP_FRAMEWORK_TARGET "${appTarget}")
    set_property(GLOBAL PROPERTY APP_FRAMEWORK_COMPONENTS "${APP_COMPONENTS}")
endfunction()

function(app_frontend)
    cmake_parse_arguments(APP "" "TECHNOLOGY;SHELL;MAIN;INDEX;VITE_CONFIG;STYLE" "COMPONENTS" ${ARGN})
    if(NOT APP_TECHNOLOGY STREQUAL "preact")
        message(FATAL_ERROR "app_frontend ERROR: unsupported frontend technology: ${APP_TECHNOLOGY}")
    endif()
    if(NOT APP_SHELL OR NOT APP_COMPONENTS)
        message(FATAL_ERROR "app_frontend ERROR: SHELL and COMPONENTS are required")
    endif()
    list(LENGTH APP_COMPONENTS componentCount)
    if(NOT componentCount EQUAL 1)
        message(FATAL_ERROR "app_frontend ERROR: the current single-panel shell needs exactly one component")
    endif()
    list(GET APP_COMPONENTS 0 component)
    if(NOT EXISTS "${APP_FRAMEWORK_DIRECTORY}/js/shells/${APP_SHELL}/main.jsx")
        message(FATAL_ERROR "app_frontend ERROR: unsupported shell: ${APP_SHELL}")
    endif()
    if(APP_MAIN)
        set(selectedMAIN "${APP_MAIN}")
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/main.jsx")
        set(selectedMAIN "${CMAKE_CURRENT_SOURCE_DIR}/main.jsx")
    else()
        set(selectedMAIN "${APP_FRAMEWORK_DIRECTORY}/js/main.jsx")
    endif()
    if(APP_INDEX)
        set(selectedINDEX "${APP_INDEX}")
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/index.html")
        set(selectedINDEX "${CMAKE_CURRENT_SOURCE_DIR}/index.html")
    else()
        set(selectedINDEX "${APP_FRAMEWORK_DIRECTORY}/js/index.html")
    endif()
    if(APP_VITE_CONFIG)
        set(selectedVITE_CONFIG "${APP_VITE_CONFIG}")
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/vite.config.mjs")
        set(selectedVITE_CONFIG "${CMAKE_CURRENT_SOURCE_DIR}/vite.config.mjs")
    else()
        set(selectedVITE_CONFIG "${APP_FRAMEWORK_DIRECTORY}/js/vite.config.mjs")
    endif()
    if(APP_STYLE)
        set(selectedSTYLE "${APP_STYLE}")
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/style.css")
        set(selectedSTYLE "${CMAKE_CURRENT_SOURCE_DIR}/style.css")
    else()
        set(selectedSTYLE "${APP_FRAMEWORK_DIRECTORY}/js/style.css")
    endif()
    find_program(APP_NODE_EXECUTABLE node REQUIRED)
    set(frontendSource "${CMAKE_BINARY_DIR}/frontend-source")
    file(MAKE_DIRECTORY "${frontendSource}")
    file(READ "${selectedINDEX}" frontendIndex)
    string(REPLACE "src=\"/main.jsx\"" "src=\"/@fs${selectedMAIN}\"" frontendIndex "${frontendIndex}")
    file(WRITE "${frontendSource}/index.html" "${frontendIndex}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${selectedMAIN}" "${selectedINDEX}" "${selectedVITE_CONFIG}" "${selectedSTYLE}")
    set(frontendDist "${CMAKE_BINARY_DIR}/dist")
    set(frontendStamp "${frontendDist}/index.html")
    add_custom_command(
        OUTPUT "${frontendStamp}"
        COMMAND "${CMAKE_COMMAND}" -E env
            "APP_COMPONENT=${component}"
            "APP_SHELL=${APP_SHELL}"
            "APP_SOURCE_DIRECTORY=${frontendSource}"
            "APP_MAIN_FILE=${selectedMAIN}"
            "APP_INDEX_FILE=${frontendSource}/index.html"
            "APP_STYLE_FILE=${selectedSTYLE}"
            "APP_DIST_DIRECTORY=${frontendDist}"
            "${APP_NODE_EXECUTABLE}" "${APP_FRAMEWORK_DIRECTORY}/js/node_modules/vite/bin/vite.js"
            build --config "${selectedVITE_CONFIG}"
        DEPENDS
            "${selectedMAIN}" "${selectedINDEX}" "${selectedVITE_CONFIG}" "${selectedSTYLE}"
            "${APP_FRAMEWORK_DIRECTORY}/js/shells/${APP_SHELL}/main.jsx"
            "${APP_COMPONENTS_DIRECTORY}/${component}/controller.js"
            "${APP_COMPONENTS_DIRECTORY}/${component}/view.jsx"
        COMMENT "Building ${PROJECT_NAME} frontend"
        VERBATIM
    )
    add_custom_target(app_frontend ALL DEPENDS "${frontendStamp}")
    set_property(GLOBAL PROPERTY APP_FRONTEND_DIRECTORY "${frontendDist}")
    set_property(GLOBAL PROPERTY APP_NODE_EXECUTABLE "${APP_NODE_EXECUTABLE}")
    get_property(appTarget GLOBAL PROPERTY APP_FRAMEWORK_TARGET)
    if(appTarget)
        target_compile_definitions(app_framework PRIVATE APP_FRONTEND_BUILD_DIRECTORY="${frontendDist}")
    endif()
endfunction()

function(app_test)
    get_property(appTarget GLOBAL PROPERTY APP_FRAMEWORK_TARGET)
    get_property(frontendDist GLOBAL PROPERTY APP_FRONTEND_DIRECTORY)
    get_property(components GLOBAL PROPERTY APP_FRAMEWORK_COMPONENTS)
    get_property(nodeExecutable GLOBAL PROPERTY APP_NODE_EXECUTABLE)
    if(NOT appTarget OR NOT frontendDist OR NOT components)
        message(FATAL_ERROR "app_test ERROR: call app_backend() and app_frontend() first")
    endif()
    list(LENGTH components componentCount)
    if(NOT componentCount EQUAL 1)
        message(FATAL_ERROR "app_test ERROR: the current test runner needs exactly one component")
    endif()
    list(GET components 0 component)
    add_test(NAME "${PROJECT_NAME}_contract"
        COMMAND "${nodeExecutable}" "${APP_FRAMEWORK_DIRECTORY}/js/node_modules/vitest/vitest.mjs"
            run --config "${APP_FRAMEWORK_DIRECTORY}/js/vite.config.mjs")
    set_tests_properties("${PROJECT_NAME}_contract" PROPERTIES
        WORKING_DIRECTORY "${APP_FRAMEWORK_DIRECTORY}/js"
        ENVIRONMENT "APP_COMPONENT=${component};APP_SOURCE_DIRECTORY=${CMAKE_CURRENT_SOURCE_DIR};APP_EXECUTABLE=$<TARGET_FILE:${appTarget}>;APP_DIST_DIRECTORY=${frontendDist}")
endfunction()

function(app_install)
    cmake_parse_arguments(APP "" "TARGET;LINK_NAME" "" ${ARGN})
    get_property(defaultTarget GLOBAL PROPERTY APP_FRAMEWORK_TARGET)
    get_property(frontendDist GLOBAL PROPERTY APP_FRONTEND_DIRECTORY)
    if(NOT APP_TARGET)
        set(APP_TARGET "${defaultTarget}")
    endif()
    if(NOT APP_TARGET OR NOT frontendDist)
        message(FATAL_ERROR "app_install ERROR: call app_backend() and app_frontend() first")
    endif()
    if(NOT APP_LINK_NAME)
        set(APP_LINK_NAME "${PROJECT_NAME}")
    endif()
    set(APP_INSTALL_LINK_DIRECTORY "" CACHE PATH "Optional directory for an application executable symlink")
    install(TARGETS "${APP_TARGET}" RUNTIME DESTINATION bin)
    install(DIRECTORY "${frontendDist}/" DESTINATION "share/${PROJECT_NAME}")
    if(APP_INSTALL_LINK_DIRECTORY)
        install(CODE "
            file(MAKE_DIRECTORY \"${APP_INSTALL_LINK_DIRECTORY}\")
            execute_process(COMMAND \"${CMAKE_COMMAND}\" -E create_symlink
                \"\${CMAKE_INSTALL_PREFIX}/bin/${APP_TARGET}\"
                \"${APP_INSTALL_LINK_DIRECTORY}/${APP_LINK_NAME}\")
        ")
    endif()
endfunction()
