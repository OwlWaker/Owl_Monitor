# 纯函数单元测试：只包含头文件里的值类型、布局、历史与缓动，不链接图形库
# Pure unit tests: value types, layout, history and easing from the headers only
add_executable(owl_monitor_tests test_owl_monitor.cpp)
target_include_directories(owl_monitor_tests PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_compile_features(owl_monitor_tests PRIVATE cxx_std_20)
target_compile_options(owl_monitor_tests PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
add_test(NAME owl_monitor_tests COMMAND owl_monitor_tests)

# visual_ui 的 GPU/像素测试按需构建（-DOWL_BUILD_VISUAL_UI_TESTS=ON）
# visual_ui's GPU/pixel tests are opt-in
if(OWL_BUILD_VISUAL_UI_TESTS)
    add_subdirectory(visual_ui)
endif()
