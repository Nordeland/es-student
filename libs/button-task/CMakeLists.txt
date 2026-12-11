add_library(button_task STATIC src/button-task.c)
target_include_directories(button_task PUBLIC include)
target_link_libraries(button_task PRIVATE pico_stdlib platform systime)