cmake_minimum_required(VERSION 3.25)

# 最低支持的 macOS 版本。必须显式指定：不设的话 Clang 会跟随 SDK 版本
# （例如 SDK 27.0 → minos 27.0），在 macOS 26.2 上会直接无法启动。
# 必须与 scripts/package_dmg.sh 里的 MIN_MACOS 保持一致。
# Minimum supported macOS. Must be explicit: otherwise Clang inherits the SDK version
# (e.g. SDK 27.0 → minos 27.0) and the app cannot launch on macOS 26.2 at all.
if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "26.2" CACHE STRING "Minimum supported macOS version" FORCE)
endif()

project(OwlMonitor LANGUAGES CXX OBJCXX)

# 纯函数单元测试默认一起构建；-DOWL_BUILD_TESTS=OFF 可只留应用
# Unit tests are built by default; -DOWL_BUILD_TESTS=OFF leaves only the app
option(OWL_BUILD_TESTS "Build the unit tests" ON)
# visual_ui 的 GPU/像素测试默认不构建；需要时用 -DOWL_BUILD_VISUAL_UI_TESTS=ON
# The visual_ui GPU/pixel tests are off by default; enable with -DOWL_BUILD_VISUAL_UI_TESTS=ON
option(OWL_BUILD_VISUAL_UI_TESTS "Build the embedded visual_ui tests" OFF)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "$<1:${CMAKE_SOURCE_DIR}/target>")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "$<1:${CMAKE_SOURCE_DIR}/target>")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "$<1:${CMAKE_SOURCE_DIR}/target>")

# 编辑器（.vscode）读 compile_commands.json 来解析头文件与宏；应用与 visual_ui
# 两个目标的编译命令都写进同一份文件。
# The editor reads compile_commands.json; both the app and visual_ui land in the same file.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ——————————————————— visual_ui：已并入 src/ ———————————————————
# UI 的图元与文字由 visual_ui（Vulkan / MoltenVK）绘制。它的源码不再单独占一个
# src/，而是与本应用一起放在本仓库唯一的 src/ 目录里；下面只把它编成一个静态库。
# The visual_ui sources live in the same single src/ directory as the app; this section
# only builds them as a static library.
#
# macOS 上 Vulkan 由 MoltenVK 提供，着色器在构建期用 glslc 编成 SPIR-V。
# On macOS Vulkan runs on MoltenVK and glslc compiles the shaders to SPIR-V at build time.
find_path(VULKAN_INCLUDE_DIR vulkan/vulkan_core.h HINTS /opt/homebrew/include /usr/local/include)
find_library(MOLTENVK_LIBRARY NAMES MoltenVK HINTS /opt/homebrew/lib /usr/local/lib)
find_program(GLSLC_EXECUTABLE NAMES glslc HINTS /opt/homebrew/bin /usr/local/bin)
if(NOT VULKAN_INCLUDE_DIR OR NOT MOLTENVK_LIBRARY OR NOT GLSLC_EXECUTABLE)
    message(FATAL_ERROR
        "Vulkan toolchain not found. Install it with: brew install molten-vk vulkan-headers shaderc")
endif()

add_library(MoltenVK::MoltenVK UNKNOWN IMPORTED)
set_target_properties(MoltenVK::MoltenVK PROPERTIES IMPORTED_LOCATION "${MOLTENVK_LIBRARY}")

# 着色器：GLSL 源码在 src/visual_ui_shaders.h，构建期提取成临时文件、用 glslc 编成
# SPIR-V，再包进 build 目录下的 visual_ui_spirv.h；运行期没有编译步骤。
# The GLSL source sits in src/visual_ui_shaders.h; at build time each body is extracted,
# compiled by glslc and embedded in visual_ui_spirv.h, with no runtime shader compilation.
set(SHADER_SOURCE_HEADER "${CMAKE_CURRENT_SOURCE_DIR}/src/visual_ui_shaders.h")
set(SPV_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders")
file(MAKE_DIRECTORY "${SPV_DIR}")

set(SHADER_ENTRIES
    "kShapeVertSpv=ui_shape.vert"
    "kRectFragSpv=ui_rect.frag=ui_common"
    "kShadowFragSpv=ui_shadow.frag=ui_common"
    "kLineFragSpv=ui_line.frag=ui_common"
    "kFontVertSpv=ui_font.vert"
    "kFontFragSpv=ui_font.frag=ui_common"
    "kImageFragSpv=ui_image.frag=ui_common")

set(SPV_OUTPUTS "")
set(SHADER_PAIRS "")
foreach(entry IN LISTS SHADER_ENTRIES)
    string(REPLACE "=" ";" pair "${entry}")
    list(GET pair 0 name)
    list(GET pair 1 file)
    list(LENGTH pair pair_length)
    if(pair_length GREATER 2)
        list(GET pair 2 common)
    else()
        set(common "")
    endif()
    set(glsl "${SPV_DIR}/${file}")
    set(spv "${SPV_DIR}/${file}.spv")

    add_custom_command(
        OUTPUT "${glsl}"
        COMMAND ${CMAKE_COMMAND} "-DHEADER=${SHADER_SOURCE_HEADER}" "-DNAME=${file}"
                "-DCOMMON=${common}" "-DOUT=${glsl}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ExtractShaders.cmake"
        DEPENDS "${SHADER_SOURCE_HEADER}"
                "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ExtractShaders.cmake"
        COMMENT "Extracting ${file} from visual_ui_shaders.h"
        VERBATIM)

    add_custom_command(
        OUTPUT "${spv}"
        COMMAND "${GLSLC_EXECUTABLE}" --target-env=vulkan1.1 "${glsl}" -o "${spv}"
        DEPENDS "${glsl}"
        COMMENT "Compiling ${file} to SPIR-V"
        VERBATIM)

    list(APPEND SPV_OUTPUTS "${spv}")
    if(SHADER_PAIRS STREQUAL "")
        set(SHADER_PAIRS "${name}=${spv}")
    else()
        set(SHADER_PAIRS "${SHADER_PAIRS}|${name}=${spv}")
    endif()
endforeach()

set(EMBED_HEADER "${CMAKE_CURRENT_BINARY_DIR}/visual_ui_spirv.h")
add_custom_command(
    OUTPUT "${EMBED_HEADER}"
    COMMAND ${CMAKE_COMMAND} "-DOUT=${EMBED_HEADER}" "-DPAIRS=${SHADER_PAIRS}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedSpirv.cmake"
    DEPENDS ${SPV_OUTPUTS} "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedSpirv.cmake"
    COMMENT "Embedding the SPIR-V into visual_ui_spirv.h"
    VERBATIM)

add_library(visual_ui STATIC
    src/context.cpp
    src/context_device.cpp
    src/context_frame.cpp
    src/context_swapchain.cpp
    src/context_texture.cpp
    src/platform_glue.cpp
    src/font.cpp
    src/vu_renderer.cpp)

add_custom_target(visual_ui_spirv_header ALL DEPENDS "${EMBED_HEADER}")
add_dependencies(visual_ui visual_ui_spirv_header)

# 公开头在 src/ 下（visual_ui.hpp / font.hpp / color.hpp / color_palette.hpp）；
# stb、Vulkan 头与构建期生成的 SPIR-V 头只给实现单元。
# Public headers are under src/; stb, Vulkan and the generated SPIR-V header stay private.
target_include_directories(visual_ui
    PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>"
    PRIVATE
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/deps>"
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>"
        "$<BUILD_INTERFACE:${VULKAN_INCLUDE_DIR}>")

target_link_libraries(visual_ui PRIVATE
    "-framework Cocoa"
    "-framework QuartzCore"
    "-framework Foundation"
    MoltenVK::MoltenVK)

target_compile_features(visual_ui PUBLIC cxx_std_20)
target_compile_options(visual_ui PRIVATE -Wall -Wextra -Wpedantic -Wshadow)

# ——————————————————— GLFW：随仓库分发 ———————————————————
# GLFW 源码在 deps/glfw；配置与构建都不再联网。
# GLFW source is vendored under deps/glfw; configure and build never touch the network.
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/deps/glfw" "${CMAKE_BINARY_DIR}/glfw")

# ——————————————————— 应用 ———————————————————
add_executable(owl_monitor
    # 应用入口
    src/main.cpp

    # 系统层：进程控制 / 采样 / 应用查询 / 系统环境
    src/process_control.cpp
    src/sampler.cpp
    src/apps.mm
    src/environment.mm

    # 平台层：GLFW 窗口与输入（C++）+ 原生窗口细节与确认 sheet（ObjC++）
    src/window.cpp
    src/input.cpp
    src/cocoa_window.mm
    src/confirm_sheet.mm

    # 渲染层：visual_ui 前端（点→像素、文字缓存、裁剪、应用图标）
    src/renderer.cpp

    # UI 层：状态机 / 更新 / 绘制 / 布局 / 控件 / 图表 / 主题 / 四个页面
    src/task_manager_update.cpp
    src/task_manager_draw.cpp
    src/chrome_layout.cpp
    src/widgets.cpp
    src/charts.cpp
    src/theme.cpp
    src/draw_util.cpp
    src/overview_page.cpp
    src/processes_page.cpp
    src/settings_page.cpp
    src/about_page.cpp
)

# 版本号：与打包脚本一致，取自 git 的最近标签（去掉前缀 v）；没有 git 时回退 dev。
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
)

if(APPLE)
    find_library(APPKIT_FRAMEWORK AppKit REQUIRED)
    target_link_libraries(owl_monitor PRIVATE
        ${APPKIT_FRAMEWORK}
    )
endif()

target_compile_features(owl_monitor PRIVATE cxx_std_20)
target_compile_options(owl_monitor PRIVATE -Wall -Wextra)
# visual_ui 提供公开头、静态库以及它自己的 Cocoa / QuartzCore / Foundation / MoltenVK 链接需求
# visual_ui provides the public headers, the static library and its own framework link requirements
target_link_libraries(owl_monitor PRIVATE visual_ui glfw)

if(APPLE)
    # macOS 系统信息：进程枚举/任务信息（libproc）+ GPU 硬件信息（IOKit framework）
    find_library(IOKIT_FRAMEWORK IOKit REQUIRED)
    # 前台应用识别 + 窗口应用枚举（system.mm 用 NSWorkspace / CoreGraphics）
    find_library(COREGRAPHICS_FRAMEWORK CoreGraphics REQUIRED)
    target_link_libraries(owl_monitor PRIVATE proc ${IOKIT_FRAMEWORK} ${COREGRAPHICS_FRAMEWORK})
endif()

# 纯函数单元测试默认构建，ctest 运行；visual_ui 的 GPU 测试按需打开
# Pure unit tests are built by default; visual_ui's GPU tests are opt-in
if(OWL_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
