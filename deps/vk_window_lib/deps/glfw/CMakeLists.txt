project(GLFW VERSION 3.4.0 LANGUAGES C)

find_package(Threads REQUIRED)

# Explicitly list Cocoa and the GLFW shared implementation it links.
add_library(glfw STATIC
    src/context.c
    src/init.c
    src/input.c
    src/monitor.c
    src/platform.c
    src/vulkan.c
    src/window.c
    src/egl_context.c
    src/osmesa_context.c
    src/null_init.c
    src/null_monitor.c
    src/null_window.c
    src/null_joystick.c
    src/cocoa_time.c
    src/posix_module.c
    src/posix_thread.c
    src/cocoa_init.m
    src/cocoa_joystick.m
    src/cocoa_monitor.m
    src/cocoa_window.m
    src/nsgl_context.m)
target_compile_definitions(glfw PRIVATE _GLFW_COCOA)
target_compile_options(glfw PRIVATE -Wall)
target_include_directories(glfw PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>")
target_link_libraries(glfw PRIVATE Threads::Threads "-framework Cocoa" "-framework IOKit" "-framework CoreFoundation")
set_target_properties(glfw PROPERTIES
    OUTPUT_NAME vk_window_lib_glfw
    POSITION_INDEPENDENT_CODE ON
    C_STANDARD 99
    C_EXTENSIONS OFF)
