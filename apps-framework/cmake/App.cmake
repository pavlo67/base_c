include_guard(GLOBAL)
enable_testing()

get_filename_component(APP_FRAMEWORK_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(APP_BASE_URL "" CACHE STRING "Running backend for the contract tests of a frontend-only application")

function(app_find_component_directory component outputVariable)
    app_find_optional_component_directory("${component}" componentDirectory)
    if(NOT componentDirectory)
        message(FATAL_ERROR "app_find_component_directory ERROR: unknown component ${component} in APP_COMPONENTS_DIRECTORIES")
    endif()
    set(${outputVariable} "${componentDirectory}" PARENT_SCOPE)
endfunction()

# outputVariable: the component directory, empty when the component is unavailable
function(app_find_optional_component_directory component outputVariable)
    if(NOT APP_COMPONENTS_DIRECTORIES)
        message(FATAL_ERROR "app_find_optional_component_directory ERROR: APP_COMPONENTS_DIRECTORIES is required")
    endif()
    set(componentDirectories)
    foreach(componentRoot IN LISTS APP_COMPONENTS_DIRECTORIES)
        get_filename_component(componentDirectory "${componentRoot}/${component}" ABSOLUTE)
        # a component with an external backend (in another process) has component.yaml without CMakeLists.txt
        if(EXISTS "${componentDirectory}/CMakeLists.txt" OR EXISTS "${componentDirectory}/component.yaml")
            list(APPEND componentDirectories "${componentDirectory}")
        endif()
    endforeach()
    list(LENGTH componentDirectories componentDirectoryCount)
    if(componentDirectoryCount GREATER 1)
        message(FATAL_ERROR "app_find_optional_component_directory ERROR: component ${component} is ambiguous in APP_COMPONENTS_DIRECTORIES")
    endif()
    set(componentDirectory "")
    if(componentDirectoryCount EQUAL 1)
        list(GET componentDirectories 0 componentDirectory)
    endif()
    set(${outputVariable} "${componentDirectory}" PARENT_SCOPE)
endfunction()

# splits optional components into available and missing ones
function(app_split_optional_components optionalComponents availableVariable missingVariable)
    set(availableComponents)
    set(missingComponents)
    foreach(component IN LISTS optionalComponents)
        app_find_optional_component_directory("${component}" componentDirectory)
        if(componentDirectory)
            list(APPEND availableComponents "${component}")
        else()
            list(APPEND missingComponents "${component}")
        endif()
    endforeach()
    set(${availableVariable} "${availableComponents}" PARENT_SCOPE)
    set(${missingVariable} "${missingComponents}" PARENT_SCOPE)
endfunction()

function(app_backend)
    cmake_parse_arguments(APP "" "TECHNOLOGY;ENTRY" "COMPONENTS;OPTIONAL_COMPONENTS" ${ARGN})
    if(NOT APP_TECHNOLOGY STREQUAL "cpp")
        message(FATAL_ERROR "app_backend ERROR: unsupported backend technology: ${APP_TECHNOLOGY}")
    endif()
    if(NOT APP_ENTRY OR NOT APP_COMPONENTS)
        message(FATAL_ERROR "app_backend ERROR: ENTRY and COMPONENTS are required")
    endif()
    if(NOT TARGET app_framework)
        add_subdirectory("${APP_FRAMEWORK_DIRECTORY}/cpp" "${CMAKE_BINARY_DIR}/app_framework")
    endif()
    app_split_optional_components("${APP_OPTIONAL_COMPONENTS}" availableOptionalComponents missingOptionalComponents)
    list(APPEND APP_COMPONENTS ${availableOptionalComponents})
    foreach(component IN LISTS APP_COMPONENTS)
        app_find_component_directory("${component}" componentDirectory)
        if(NOT EXISTS "${componentDirectory}/CMakeLists.txt")
            message(FATAL_ERROR "app_backend ERROR: component ${component} has an external backend: list it in app_frontend() only")
        endif()
        if(NOT TARGET app_component_${component})
            add_subdirectory("${componentDirectory}" "${CMAKE_BINARY_DIR}/components/${component}")
        endif()
    endforeach()
    set(appTarget "${PROJECT_NAME}")
    add_executable(${appTarget} "${APP_ENTRY}")
    target_link_libraries(${appTarget} PRIVATE app_framework)
    foreach(component IN LISTS APP_COMPONENTS)
        app_find_component_directory("${component}" componentDirectory)
        get_filename_component(componentRoot "${componentDirectory}" DIRECTORY)
        # the component root allows including "<component>/<header>" without relative paths
        target_include_directories(${appTarget} PRIVATE "${componentDirectory}" "${componentRoot}")
        target_link_libraries(${appTarget} PRIVATE "app_component_${component}")
    endforeach()
    # APP_COMPONENT_<NAME> is 1 for an available optional component and 0 for a missing one
    foreach(component IN LISTS availableOptionalComponents)
        string(TOUPPER "${component}" componentDefine)
        target_compile_definitions(${appTarget} PRIVATE "APP_COMPONENT_${componentDefine}=1")
    endforeach()
    foreach(component IN LISTS missingOptionalComponents)
        string(TOUPPER "${component}" componentDefine)
        target_compile_definitions(${appTarget} PRIVATE "APP_COMPONENT_${componentDefine}=0")
        message(STATUS "app_backend: optional component ${component} is unavailable")
    endforeach()
    set_property(GLOBAL PROPERTY APP_FRAMEWORK_TARGET "${appTarget}")
    set_property(GLOBAL PROPERTY APP_FRAMEWORK_COMPONENTS "${APP_COMPONENTS}")
endfunction()

function(app_frontend)
    cmake_parse_arguments(APP "" "TECHNOLOGY;INDEX;VITE_CONFIG;STYLE;TITLE" "COMPONENTS;OPTIONAL_COMPONENTS;MISSING_COMPONENTS" ${ARGN})
    if(NOT APP_TECHNOLOGY STREQUAL "preact")
        message(FATAL_ERROR "app_frontend ERROR: unsupported frontend technology: ${APP_TECHNOLOGY}")
    endif()
    if(NOT APP_COMPONENTS)
        message(FATAL_ERROR "app_frontend ERROR: COMPONENTS is required")
    endif()
    app_split_optional_components("${APP_OPTIONAL_COMPONENTS}" availableOptionalComponents missingOptionalComponents)
    list(APPEND APP_COMPONENTS ${availableOptionalComponents})
    list(APPEND APP_MISSING_COMPONENTS ${missingOptionalComponents})
    if(NOT APP_TITLE)
        set(APP_TITLE "${PROJECT_NAME}")
    endif()
    set(selectedMAIN "${CMAKE_CURRENT_SOURCE_DIR}/main.jsx")
    if(NOT EXISTS "${selectedMAIN}")
        message(FATAL_ERROR "app_frontend ERROR: application frontend entry is missing: ${selectedMAIN}")
    endif()
    set(componentDirectories)
    set(frontendComponentSources)
    foreach(component IN LISTS APP_COMPONENTS)
        app_find_component_directory("${component}" componentDirectory)
        list(APPEND componentDirectories "${componentDirectory}")
        file(GLOB componentFrontendSources CONFIGURE_DEPENDS "${componentDirectory}/*.js" "${componentDirectory}/*.jsx"
            "${componentDirectory}/*.css")
        list(FILTER componentFrontendSources EXCLUDE REGEX "\\.test\\.js$")
        list(APPEND frontendComponentSources ${componentFrontendSources})
    endforeach()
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
    set(componentDirectoriesFile "${frontendSource}/app-component-directories.json")
    set(componentDirectoriesJson "{\n")
    set(componentSeparator "")
    foreach(component IN LISTS APP_COMPONENTS)
        app_find_component_directory("${component}" componentDirectory)
        string(APPEND componentDirectoriesJson "${componentSeparator}    \"${component}\": \"${componentDirectory}\"")
        set(componentSeparator ",\n")
    endforeach()
    foreach(component IN LISTS APP_MISSING_COMPONENTS)
        string(APPEND componentDirectoriesJson "${componentSeparator}    \"${component}\": \"${APP_FRAMEWORK_DIRECTORY}/js/missing-component\"")
        set(componentSeparator ",\n")
    endforeach()
    string(APPEND componentDirectoriesJson "\n}\n")
    file(CONFIGURE OUTPUT "${componentDirectoriesFile}" CONTENT "${componentDirectoriesJson}" @ONLY)
    file(GLOB frameworkFrontendSources CONFIGURE_DEPENDS
        "${APP_FRAMEWORK_DIRECTORY}/js/*.js" "${APP_FRAMEWORK_DIRECTORY}/js/*.jsx" "${APP_FRAMEWORK_DIRECTORY}/js/*.yaml"
        "${APP_FRAMEWORK_DIRECTORY}/js/missing-component/*.js" "${APP_FRAMEWORK_DIRECTORY}/js/shells/*.jsx")
    file(READ "${selectedINDEX}" frontendIndex)
    string(REPLACE "src=\"/main.jsx\"" "src=\"/@fs${selectedMAIN}\"" frontendIndex "${frontendIndex}")
    string(REGEX REPLACE "<title>[^<]*</title>" "<title>${APP_TITLE}</title>" frontendIndex "${frontendIndex}")
    file(WRITE "${frontendSource}/index.html" "${frontendIndex}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${selectedMAIN}" "${selectedINDEX}" "${selectedVITE_CONFIG}" "${selectedSTYLE}")
    set(frontendDist "${CMAKE_BINARY_DIR}/dist")
    set(frontendStamp "${frontendDist}/index.html")
    add_custom_command(
        OUTPUT "${frontendStamp}"
        COMMAND "${CMAKE_COMMAND}" -E env
            "APP_COMPONENT_DIRECTORIES_FILE=${componentDirectoriesFile}"
            "APP_SOURCE_DIRECTORY=${frontendSource}"
            "APP_MAIN_FILE=${selectedMAIN}"
            "APP_INDEX_FILE=${frontendSource}/index.html"
            "APP_STYLE_FILE=${selectedSTYLE}"
            "APP_DIST_DIRECTORY=${frontendDist}"
            "${APP_NODE_EXECUTABLE}" "${APP_FRAMEWORK_DIRECTORY}/js/node_modules/vite/bin/vite.js"
            build --config "${selectedVITE_CONFIG}"
        DEPENDS
            "${selectedMAIN}" "${selectedINDEX}" "${selectedVITE_CONFIG}" "${selectedSTYLE}"
            "${componentDirectoriesFile}" ${frameworkFrontendSources} ${frontendComponentSources}
        COMMENT "Building ${PROJECT_NAME} frontend"
        VERBATIM
    )
    add_custom_target(app_frontend ALL DEPENDS "${frontendStamp}")
    # rebuilds the distribution after each change of the frontend sources (vite build --watch); the backend serves it
    add_custom_target(app_frontend_watch
        COMMAND "${CMAKE_COMMAND}" -E env
            "APP_COMPONENT_DIRECTORIES_FILE=${componentDirectoriesFile}"
            "APP_SOURCE_DIRECTORY=${frontendSource}"
            "APP_MAIN_FILE=${selectedMAIN}"
            "APP_INDEX_FILE=${frontendSource}/index.html"
            "APP_STYLE_FILE=${selectedSTYLE}"
            "APP_DIST_DIRECTORY=${frontendDist}"
            "${APP_NODE_EXECUTABLE}" "${APP_FRAMEWORK_DIRECTORY}/js/node_modules/vite/bin/vite.js"
            build --watch --config "${selectedVITE_CONFIG}"
        USES_TERMINAL
        VERBATIM
    )
    set_property(GLOBAL PROPERTY APP_FRONTEND_DIRECTORY "${frontendDist}")
    set_property(GLOBAL PROPERTY APP_NODE_EXECUTABLE "${APP_NODE_EXECUTABLE}")
    set_property(GLOBAL PROPERTY APP_COMPONENT_DIRECTORIES "${componentDirectories}")
    set_property(GLOBAL PROPERTY APP_FRONTEND_COMPONENTS "${APP_COMPONENTS}")
    get_property(appTarget GLOBAL PROPERTY APP_FRAMEWORK_TARGET)
    if(appTarget)
        target_compile_definitions(app_framework PRIVATE APP_FRONTEND_BUILD_DIRECTORY="${frontendDist}")
    endif()
endfunction()

# A frontend-only application tests its components against the running backend APP_BASE_URL;
# ENVIRONMENT adds NAME=VALUE pairs to the test environment (e.g. APP_API_COMPONENT=machina).
function(app_test)
    cmake_parse_arguments(APP "" "" "ENVIRONMENT" ${ARGN})
    get_property(appTarget GLOBAL PROPERTY APP_FRAMEWORK_TARGET)
    get_property(frontendDist GLOBAL PROPERTY APP_FRONTEND_DIRECTORY)
    get_property(componentDirectories GLOBAL PROPERTY APP_COMPONENT_DIRECTORIES)
    get_property(nodeExecutable GLOBAL PROPERTY APP_NODE_EXECUTABLE)
    if(appTarget)
        get_property(components GLOBAL PROPERTY APP_FRAMEWORK_COMPONENTS)
        set(backendEnvironment "APP_EXECUTABLE=$<TARGET_FILE:${appTarget}>")
    else()
        get_property(components GLOBAL PROPERTY APP_FRONTEND_COMPONENTS)
        if(NOT APP_BASE_URL)
            message(STATUS "app_test: APP_BASE_URL is empty, contract tests of ${PROJECT_NAME} are not registered")
            return()
        endif()
        set(backendEnvironment "APP_BASE_URL=${APP_BASE_URL}")
    endif()
    if(NOT frontendDist OR NOT components OR NOT componentDirectories)
        message(FATAL_ERROR "app_test ERROR: call app_frontend() first")
    endif()
    foreach(component IN LISTS components)
        app_find_component_directory("${component}" componentDirectory)
        add_test(NAME "${PROJECT_NAME}_${component}_contract"
            COMMAND "${nodeExecutable}" "${APP_FRAMEWORK_DIRECTORY}/js/node_modules/vitest/vitest.mjs"
                run --config "${APP_FRAMEWORK_DIRECTORY}/js/vite.config.mjs")
        set_tests_properties("${PROJECT_NAME}_${component}_contract" PROPERTIES
            WORKING_DIRECTORY "${APP_FRAMEWORK_DIRECTORY}/js"
            ENVIRONMENT "APP_COMPONENT=${component};APP_COMPONENT_DIRECTORY=${componentDirectory};APP_SOURCE_DIRECTORY=${CMAKE_CURRENT_SOURCE_DIR};${backendEnvironment};APP_DIST_DIRECTORY=${frontendDist};${APP_ENVIRONMENT}")
    endforeach()
    # the framework part of the backend (health, frontend files, caching): js/server.test.js
    if(appTarget)
        add_test(NAME "${PROJECT_NAME}_server"
            COMMAND "${nodeExecutable}" "${APP_FRAMEWORK_DIRECTORY}/js/node_modules/vitest/vitest.mjs"
                run --config "${APP_FRAMEWORK_DIRECTORY}/js/vite.config.mjs")
        set_tests_properties("${PROJECT_NAME}_server" PROPERTIES
            WORKING_DIRECTORY "${APP_FRAMEWORK_DIRECTORY}/js"
            ENVIRONMENT "APP_TEST_ROOT=${APP_FRAMEWORK_DIRECTORY}/js;APP_TEST_FILE=server.test.js;${backendEnvironment};APP_DIST_DIRECTORY=${frontendDist}")
    endif()
endfunction()

function(app_install)
    cmake_parse_arguments(APP "" "TARGET;LINK_NAME" "" ${ARGN})
    get_property(defaultTarget GLOBAL PROPERTY APP_FRAMEWORK_TARGET)
    get_property(frontendDist GLOBAL PROPERTY APP_FRONTEND_DIRECTORY)
    if(NOT APP_TARGET)
        set(APP_TARGET "${defaultTarget}")
    endif()
    if(NOT frontendDist)
        message(FATAL_ERROR "app_install ERROR: call app_frontend() first")
    endif()
    if(NOT APP_TARGET)
        # frontend-only application: only its distribution is installed
        install(DIRECTORY "${frontendDist}/" DESTINATION "share/${PROJECT_NAME}")
        return()
    endif()
    if(NOT APP_LINK_NAME)
        set(APP_LINK_NAME "${PROJECT_NAME}")
    endif()
    set(APP_INSTALL_LINK_DIRECTORY "" CACHE PATH "Optional directory for an application executable symlink")
    install(TARGETS "${APP_TARGET}" RUNTIME DESTINATION bin)
    install(DIRECTORY "${frontendDist}/" DESTINATION "share/${PROJECT_NAME}")
    if(APP_INSTALL_LINK_DIRECTORY)
        install(CODE "
            get_filename_component(appInstallBinDirectory \"\${CMAKE_INSTALL_PREFIX}/bin\" ABSOLUTE)
            get_filename_component(appLinkDirectory \"${APP_INSTALL_LINK_DIRECTORY}\" ABSOLUTE)
            if(NOT appLinkDirectory STREQUAL appInstallBinDirectory)
                file(MAKE_DIRECTORY \"${APP_INSTALL_LINK_DIRECTORY}\")
                execute_process(COMMAND \"${CMAKE_COMMAND}\" -E create_symlink
                    \"\${CMAKE_INSTALL_PREFIX}/bin/${APP_TARGET}\"
                    \"${APP_INSTALL_LINK_DIRECTORY}/${APP_LINK_NAME}\")
            endif()
        ")
    endif()
endfunction()
