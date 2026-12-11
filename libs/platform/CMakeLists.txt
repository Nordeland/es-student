add_library(platform STATIC src/platform.c)
target_include_directories(platform PUBLIC include)
target_link_libraries(platform PRIVATE pico_stdlib)