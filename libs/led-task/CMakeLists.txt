add_library(led_task STATIC src/led-task.c)
target_include_directories(led_task PUBLIC include)
target_link_libraries(led_task PRIVATE pico_stdlib platform systime)