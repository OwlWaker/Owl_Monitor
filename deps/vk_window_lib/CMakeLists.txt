cmake_minimum_required(VERSION 3.25)
project(vk_window_lib VERSION 1.0.4 LANGUAGES CXX)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    message(FATAL_ERROR "vk_window_lib supports macOS only.")
endif()

set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
enable_language(OBJCXX)
set(CMAKE_OBJCXX_STANDARD 20)
set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

option(VK_WINDOW_LIB_BUILD_DESKTOP_DEMO "Build the desktop example" OFF)
option(VK_WINDOW_LIB_BUILD_TESTS "Build tests" OFF)
option(VK_WINDOW_LIB_WERROR "Treat project warnings as errors" ON)
option(VK_WINDOW_LIB_USE_VULKAN_LOADER "Link the Vulkan loader instead of MoltenVK directly" OFF)

set(VK_WINDOW_LIB_WARNING_FLAGS -Wall -Wextra -Wpedantic -Wshadow)
if(VK_WINDOW_LIB_WERROR)
    list(APPEND VK_WINDOW_LIB_WARNING_FLAGS -Werror)
endif()

find_path(VULKAN_INCLUDE_DIR vulkan/vulkan_core.h HINTS /opt/homebrew/include /usr/local/include REQUIRED)
find_program(GLSLC_EXECUTABLE NAMES glslc HINTS /opt/homebrew/bin /usr/local/bin REQUIRED)
include(cmake/MoltenVK.cmake)

add_subdirectory(deps/glfw)

include("${PROJECT_SOURCE_DIR}/cmake/Shaders.cmake")
add_custom_target(vk_window_lib_spirv_header DEPENDS "${EMBED_HEADER}")

set(VK_WINDOW_LIB_VULKAN_SOURCES
    src/vulkan/context.cpp
    src/vulkan/device.cpp
    src/vulkan/frame.cpp
    src/vulkan/pipelines.cpp
    src/vulkan/resources.cpp
    src/vulkan/swapchain.cpp
    src/vulkan/upload.cpp)

add_library(vk_window_lib STATIC
    src/draw_list.cpp
    src/event_queue.cpp
    src/geometry.cpp
    src/graphics_device.cpp
    src/input.cpp
    src/renderer.cpp
    src/text.cpp
    src/text_macos.cpp
    src/texture.cpp
    src/image_macos.mm
    src/triangle.cpp
    src/platform_macos.mm
    src/application.cpp
    src/window.cpp
    src/window_events.cpp
    ${VK_WINDOW_LIB_VULKAN_SOURCES})
add_library(vk_window_lib::vk_window_lib ALIAS vk_window_lib)
# Make the generated shader header an explicit dependency so it exists before parallel compilation reads it.
add_dependencies(vk_window_lib vk_window_lib_spirv_header)
# The bridge code manages Objective-C references itself, so compile it with manual reference counting.
set_source_files_properties(src/platform_macos.mm src/image_macos.mm PROPERTIES LANGUAGE OBJCXX COMPILE_OPTIONS "-fno-objc-arc")
target_compile_features(vk_window_lib PUBLIC cxx_std_20)
target_compile_options(vk_window_lib PRIVATE ${VK_WINDOW_LIB_WARNING_FLAGS})
set_property(SOURCE ${VK_WINDOW_LIB_VULKAN_SOURCES} APPEND PROPERTY INCLUDE_DIRECTORIES "${VULKAN_INCLUDE_DIR}")
set_property(SOURCE src/vulkan/pipelines.cpp APPEND PROPERTY INCLUDE_DIRECTORIES "${PROJECT_BINARY_DIR}")
target_include_directories(vk_window_lib PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_include_directories(vk_window_lib PUBLIC
    "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")
target_link_libraries(vk_window_lib PRIVATE glfw
    "-framework Cocoa" "-framework QuartzCore" "-framework CoreGraphics" "-framework CoreFoundation"
    "-framework CoreText" "-framework ImageIO" MoltenVK::MoltenVK)

if(VK_WINDOW_LIB_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

include(cmake/Install.cmake)

if(VK_WINDOW_LIB_BUILD_DESKTOP_DEMO)
    add_executable(vk_window_lib_example examples/main.cpp)
    target_link_libraries(vk_window_lib_example PRIVATE vk_window_lib::vk_window_lib)
    target_compile_options(vk_window_lib_example PRIVATE ${VK_WINDOW_LIB_WARNING_FLAGS})
    set_target_properties(vk_window_lib_example PROPERTIES
        OUTPUT_NAME vk_window_lib RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
endif()
