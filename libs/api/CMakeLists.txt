add_library(api STATIC src/api.c src/api-callbacks.c)
target_include_directories(api PUBLIC include)
target_link_libraries(api PRIVATE pico_stdlib led_task button_task pi_task device systime stdio_text_protocol profiling)