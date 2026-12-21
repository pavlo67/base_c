string(TOLOWER "${SYSTEM}" GPIO_PLATFORM_SOURCE)
add_library(hardware_gpio gpio/gpio.cpp gpio/platforms/gpio_${GPIO_PLATFORM_SOURCE}.cpp)
if(SYSTEM STREQUAL "RPI5")
    target_sources(hardware_gpio PRIVATE gpio/pwm/pwm_sysfs.cpp gpio/pwm/pwm_sysfs_rpi5.cpp)
    target_include_directories(hardware_gpio PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/gpio/pwm)
endif()
target_include_directories(hardware_gpio PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
if(GPIO_INCLUDE_DIR)
    target_include_directories(hardware_gpio PRIVATE ${GPIO_INCLUDE_DIR})
endif()
target_link_libraries(hardware_gpio PUBLIC Threads::Threads ${RPI_LIBS})

add_executable(gpio_test gpio/gpio_test.cpp)
set_target_properties(gpio_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<1:${BIN_BASE_DIR}/_test>")
target_link_libraries(gpio_test PRIVATE stepper_platform GTest::gtest_main)

## Contract tests always use the desktop implementation, even on a Raspberry Pi.
#add_executable(gpio_contract_test gpio/gpio_contract_test.cpp gpio/gpio.cpp gpio/platforms/gpio_desktop.cpp)
#target_compile_definitions(gpio_contract_test PRIVATE GPIO_DESKTOP_TEST=1)
#target_link_libraries(gpio_contract_test PRIVATE GTest::gtest_main)
#add_test(NAME gpio_contract_test COMMAND gpio_contract_test)

# gpio probe ------------------------------------------

add_executable(gpio_probe
        gpio/probes/gpio_probe.cpp
)
set_target_properties(gpio_probe PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<1:${BIN_BASE_DIR}/_probe>")
target_link_libraries(gpio_probe PRIVATE hardware_gpio cxxopts::cxxopts)

# stepper_motor library -------------------------------

add_library(stepper_motor
        stepper_motor/stepper_motor.cpp
        stepper_motor/stepper_motor_series_helpers.cpp
        stepper_motor/smart/stepper_motor_smart.cpp
        stepper_motor/dumb/stepper_motor_dumb.cpp
        stepper_motor/dumb_dumb/stepper_motor_dumb_dumb.cpp
        stepper_motor/stepper_motor_series.cpp
)
target_link_libraries(stepper_motor PUBLIC Threads::Threads hardware_gpio)

# stepper_motor test ----------------------------------

add_executable(stepper_motor_test
        stepper_motor/stepper_motor_test.cpp
        stepper_motor/smart/stepper_motor_smart_test.cpp
        stepper_motor/dumb/stepper_motor_dumb_test.cpp
)
set_target_properties(stepper_motor_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<1:${BIN_BASE_DIR}/_test>")
target_link_libraries(stepper_motor_test PRIVATE stepper_platform GTest::gtest)

# pulses_probe ---------------------------------------

add_executable(pulses_probe stepper_motor/probes/pulses_probe.cpp)
set_target_properties(pulses_probe PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<1:${BIN_BASE_DIR}/_probe>")
target_link_libraries(pulses_probe PRIVATE stepper_platform)

# Shared platform mechanics, YAML configuration and probe.
add_library(stepper_platform
    stepper_motor/config/platform_config.cpp
    gpio/component_state_gpio.cpp
    ../lib/config/config.cpp
    ../lib/filelib.cpp
    ../lib/loglib.cpp
    ../lib/pathlib.cpp
    ../lib/strlib.cpp
)
target_link_libraries(stepper_platform PUBLIC stepper_motor yaml-cpp::yaml-cpp)
# Programs may override their source path constant with a machina.yaml path.
add_executable(platform_probe
        ../lib/parselib.cpp
        stepper_motor/probes/platform_probe.cpp
)
set_target_properties(platform_probe PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<1:${BIN_BASE_DIR}/_probe>")
target_link_libraries(platform_probe PRIVATE stepper_platform)
add_executable(stepper_platform_test
        stepper_motor/config/platform_config_test.cpp
        ../lib/parselib.cpp
)
set_target_properties(stepper_platform_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<1:${BIN_BASE_DIR}/_test>")
target_link_libraries(stepper_platform_test PRIVATE stepper_platform GTest::gtest_main)
add_test(NAME stepper_platform_test COMMAND stepper_platform_test)

add_executable(pwm_sysfs_test gpio/pwm/pwm_sysfs_test.cpp gpio/pwm/pwm_sysfs.cpp gpio/pwm/pwm_sysfs_rpi5.cpp)
set_target_properties(pwm_sysfs_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<1:${BIN_BASE_DIR}/_test>")
target_compile_definitions(pwm_sysfs_test PRIVATE GPIO_SYSFS_TEST=1)
target_link_libraries(pwm_sysfs_test PRIVATE GTest::gtest_main Threads::Threads)
add_test(NAME pwm_sysfs_test COMMAND pwm_sysfs_test)

# read_writer library and test -----------------------

add_library(hardware_read_writer
        read_writer/read_writer.cpp
        read_writer/read_writer_serial.cpp
        read_writer/read_writer_tcp.cpp
)
target_include_directories(hardware_read_writer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)

add_executable(read_writer_test read_writer/read_writer_test.cpp)
set_target_properties(read_writer_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<1:${BIN_BASE_DIR}/_test>")
target_link_libraries(read_writer_test PRIVATE hardware_read_writer GTest::gtest_main)
add_test(NAME read_writer_test COMMAND read_writer_test)

# msp library and test -------------------------------

add_library(hardware_msp
        msp/msp.cpp
        msp/msp_betaflight.cpp
        msp/msp_identify.cpp
)
target_link_libraries(hardware_msp PUBLIC hardware_read_writer)

add_executable(msp_test msp/msp_test.cpp)
set_target_properties(msp_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<1:${BIN_BASE_DIR}/_test>")
target_link_libraries(msp_test PRIVATE hardware_msp GTest::gtest_main)
add_test(NAME msp_test COMMAND msp_test)
