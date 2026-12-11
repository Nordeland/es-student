add_library(pi_task STATIC src/pi-task.c)
target_include_directories(pi_task PUBLIC include)
target_link_libraries(pi_task PRIVATE pico_stdlib systime)