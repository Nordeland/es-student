cmake_minimum_required(VERSION 3.15)
set(PICO_BOARD pico)
set(PICO_PLATFORM rp2040)
include(pico_sdk_import.cmake)

project(231_firmware_template)
pico_sdk_init()

add_compile_options(-Wall)
add_subdirectory(../libs ${CMAKE_BINARY_DIR}/libs)

target_include_directories(api PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(${PROJECT_NAME} main.c)

target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(${PROJECT_NAME}
    pico_stdlib
    platform
    api
    led_task
    button_task
    pi_task
    profiling
    stdio_text_protocol
    logging
    device
    systime
)

target_compile_definitions(profiling PUBLIC PROFILING_ENABLED=1)

pico_enable_stdio_usb(${PROJECT_NAME} 1)
pico_enable_stdio_uart(${PROJECT_NAME} 0)
pico_add_extra_outputs(${PROJECT_NAME})