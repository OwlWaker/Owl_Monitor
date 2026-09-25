cmake_minimum_required(VERSION 3.20)
project(OwlClient LANGUAGES CXX OBJCXX)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "$<1:${CMAKE_SOURCE_DIR}/target>")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "$<1:${CMAKE_SOURCE_DIR}/target>")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "$<1:${CMAKE_SOURCE_DIR}/target>")

add_executable(owl_monitor
    src/main.cpp
    src/input/input.cpp

    src/sys/system.cpp
    src/sys/frontmost.mm
    src/taskmgr/taskmgr_layout.cpp
    src/taskmgr/taskmgr_pages.cpp
    src/taskmgr/taskmgr_charts.cpp
    src/taskmgr/taskmgr_util.cpp
    src/taskmgr/ui_layout.cpp
    src/taskmgr/widgets.cpp
    src/taskmgr/panels.cpp
    src/taskmgr/panels_settings.cpp
    src/taskmgr/theme.cpp

    src/render/renderer.cpp
    src/render/metal_backend.mm
    src/render/font_renderer.cpp

    src/platform/platform.cpp
    src/platform/platform_alert.mm
    src/platform/search_field.mm
    src/platform/end_button.mm
    src/platform/iterm_runner.cpp
)

# Metal 渲染后端用 Objective-C++ 写，并开启 ARC（metal_backend.mm 里用 #error 兜底校验）。
# 着色器为 MSL 源码字符串，运行时编译，构建期不需要 SPIR-V / glslangValidator。
# The Metal backend is Objective-C++ with ARC; shaders are MSL source strings compiled
# at runtime, so no SPIR-V toolchain is needed at build time.
set_source_files_properties(src/render/metal_backend.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")

# 版本号：与打包脚本一致，取自 git 的最近标签（去掉前缀 v）；没有 git 时回退 dev。
# 关于页用它显示版本；打包脚本也用同一个标签号。
# Version: the latest git tag without the leading "v" (same source as package_dmg.sh),
# falling back to "dev" when git/tags are unavailable.
execute_process(COMMAND git -C "${CMAKE_SOURCE_DIR}" describe --tags --abbrev=0
                OUTPUT_VARIABLE OWL_VERSION
                OUTPUT_STRIP_TRAILING_WHITESPACE
                ERROR_QUIET)
if(NOT OWL_VERSION)
    set(OWL_VERSION "dev")
endif()
string(REGEX REPLACE "^v" "" OWL_VERSION "${OWL_VERSION}")
message(STATUS "OwlMonitor version: ${OWL_VERSION}")
target_compile_definitions(owl_monitor PRIVATE OWL_VERSION="${OWL_VERSION}")

target_include_directories(owl_monitor PRIVATE
    .
    src
    deps/glfw/include
)

if(APPLE)
    find_library(APPKIT_FRAMEWORK AppKit REQUIRED)
    # Metal 渲染后端：Metal 本体 + CAMetalLayer 所在的 QuartzCore
    find_library(METAL_FRAMEWORK Metal REQUIRED)
    find_library(QUARTZCORE_FRAMEWORK QuartzCore REQUIRED)
    target_link_libraries(owl_monitor PRIVATE
        ${APPKIT_FRAMEWORK}
        ${METAL_FRAMEWORK}
        ${QUARTZCORE_FRAMEWORK}
    )
endif()

include(FetchContent)
FetchContent_Declare(glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.4
    GIT_SHALLOW TRUE
)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glfw)
target_compile_features(owl_monitor PRIVATE cxx_std_20)
target_link_libraries(owl_monitor PRIVATE glfw)
if(APPLE)
    # macOS 系统信息：进程枚举/任务信息（libproc）+ GPU 硬件信息（IOKit framework）
    find_library(IOKIT_FRAMEWORK IOKit REQUIRED)
    # 前台应用识别 + 窗口应用枚举（frontmost.mm 用 NSWorkspace / CoreGraphics）
    find_library(COREGRAPHICS_FRAMEWORK CoreGraphics REQUIRED)
    target_link_libraries(owl_monitor PRIVATE proc ${IOKIT_FRAMEWORK} ${COREGRAPHICS_FRAMEWORK})
endif()
