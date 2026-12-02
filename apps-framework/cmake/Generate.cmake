include_guard(GLOBAL)

function(app_generate)
    cmake_parse_arguments(APP "" "MANIFEST;OUTPUT" "" ${ARGN})
    if(NOT APP_MANIFEST OR NOT APP_OUTPUT)
        message(FATAL_ERROR "app_generate ERROR: MANIFEST and OUTPUT are required")
    endif()
    get_filename_component(manifestPath "${APP_MANIFEST}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    get_filename_component(outputPath "${APP_OUTPUT}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    find_program(APP_GENERATOR_NODE_EXECUTABLE node REQUIRED)
    file(GLOB generatorFiles CONFIGURE_DEPENDS "${APP_FRAMEWORK_DIRECTORY}/generator/*")
    file(GLOB componentDescriptions CONFIGURE_DEPENDS "${APP_COMPONENTS_DIRECTORY}/*/component.json")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${manifestPath}" ${generatorFiles} ${componentDescriptions})
    execute_process(
        COMMAND "${APP_GENERATOR_NODE_EXECUTABLE}" "${APP_FRAMEWORK_DIRECTORY}/generator/generate.mjs"
            --manifest "${manifestPath}"
            --output "${outputPath}"
            --components "${APP_COMPONENTS_DIRECTORY}"
        RESULT_VARIABLE generatorResult
        OUTPUT_VARIABLE generatorOutput
        ERROR_VARIABLE generatorError
    )
    if(NOT generatorResult EQUAL 0)
        file(REMOVE_RECURSE "${outputPath}")
        message(FATAL_ERROR "app_generate ERROR: ${generatorError}${generatorOutput}")
    endif()
endfunction()
