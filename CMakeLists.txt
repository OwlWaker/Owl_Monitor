cmake_minimum_required(VERSION 3.25)

if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "26.2" CACHE STRING "Minimum supported macOS version" FORCE)
endif()

project(OwlMonitor LANGUAGES CXX OBJCXX)

option(OWL_BUILD_TESTS "Build the unit tests" ON)
option(OWL_BUILD_GPU_TESTS "Build the GPU readback smoke test" OFF)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/target")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/target")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/target")
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_OBJCXX_STANDARD 20)
set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)

set(VK_WINDOW_LIB_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(VK_WINDOW_LIB_BUILD_DESKTOP_DEMO OFF CACHE BOOL "" FORCE)
set(VK_WINDOW_LIB_WERROR OFF CACHE BOOL "Treat vk_window_lib warnings as errors" FORCE)
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/deps/vk_window_lib"
                 "${CMAKE_BINARY_DIR}/vk_window_lib")

execute_process(COMMAND git -C "${CMAKE_SOURCE_DIR}" describe --tags --abbrev=0
                OUTPUT_VARIABLE OWL_VERSION
                OUTPUT_STRIP_TRAILING_WHITESPACE
                ERROR_QUIET)
if(NOT OWL_VERSION)
    set(OWL_VERSION "dev")
endif()
string(REGEX REPLACE "^v" "" OWL_VERSION "${OWL_VERSION}")
message(STATUS "OwlMonitor version: ${OWL_VERSION}")

if(APPLE)
    find_library(IOKIT_FRAMEWORK IOKit REQUIRED)
    find_library(COREGRAPHICS_FRAMEWORK CoreGraphics REQUIRED)
    find_library(APPKIT_FRAMEWORK AppKit REQUIRED)
endif()

add_library(owl_monitor_app STATIC src/owl_monitor.cpp src/system.mm)
target_include_directories(owl_monitor_app PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_options(owl_monitor_app PRIVATE -Wall -Wextra)
target_compile_definitions(owl_monitor_app PRIVATE OWL_VERSION="${OWL_VERSION}")
target_link_libraries(owl_monitor_app PUBLIC vk_window_lib::vk_window_lib)
if(APPLE)
    target_link_libraries(owl_monitor_app PRIVATE proc ${IOKIT_FRAMEWORK}
                          ${COREGRAPHICS_FRAMEWORK} ${APPKIT_FRAMEWORK})
endif()

add_executable(owl_monitor src/main.cpp)
target_compile_options(owl_monitor PRIVATE -Wall -Wextra)
target_link_libraries(owl_monitor PRIVATE owl_monitor_app)

if(OWL_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
