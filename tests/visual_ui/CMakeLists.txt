# 纯函数与内部辅助的单元测试：不建窗口、不建设备，直接断言返回值。内部头会把 Vulkan/ObjC/stb 的头一起
# 带进来，所以本测试要能看见它们，但仍不调用任何图形入口
# Unit tests over the pure helpers and the internal text decoder: no window and no device, assertions on
# return values only. The internal header drags the Vulkan/ObjC/stb headers along, so this test has to see
# them, yet it still calls no graphics entry point
add_executable(visual_ui_tests test_visual_ui.cpp)
target_link_libraries(visual_ui_tests PRIVATE visual_ui)
target_include_directories(visual_ui_tests PRIVATE "${VULKAN_INCLUDE_DIR}")
target_compile_options(visual_ui_tests PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
add_dependencies(visual_ui_tests visual_ui_spirv_header)
add_test(NAME visual_ui_tests COMMAND visual_ui_tests)

# 管线自检：真建设备并编译着色器、建三条管线，但仍不建窗口、不挂图层
# Pipeline self check: a real device, a real shader compile and real pipelines, still with no window and
# no layer
add_executable(visual_ui_pipeline_test test_pipeline.cpp)
target_link_libraries(visual_ui_pipeline_test PRIVATE visual_ui)
target_compile_options(visual_ui_pipeline_test PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
add_dependencies(visual_ui_pipeline_test visual_ui_spirv_header)
add_test(NAME visual_ui_pipeline_test COMMAND visual_ui_pipeline_test)

# 离屏跑帧：一块裸 CAMetalLayer 就够，不开窗口、不跑应用，用来走一遍多缓冲那条路
# Offscreen frames: a bare CAMetalLayer is enough, no window and no application, used to walk the multi
# buffer path
add_executable(visual_ui_frames_test test_frames.cpp)
target_link_libraries(visual_ui_frames_test PRIVATE visual_ui)
target_include_directories(visual_ui_frames_test PRIVATE "${VULKAN_INCLUDE_DIR}")
target_compile_options(visual_ui_frames_test PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
add_dependencies(visual_ui_frames_test visual_ui_spirv_header)
add_test(NAME visual_ui_frames_test COMMAND visual_ui_frames_test)

# 像素读回：离屏画一个已知矩形，把呈现的图像读回来断言中心是红色、角落是透明，这是唯一检查
# 着色器实际输出的用例
# Pixel readback: draw a known rectangle offscreen, read the presented image back and assert the
# centre is red and the corner transparent; the only test that checks what the shaders actually write
add_executable(visual_ui_pixels_test test_pixels.cpp)
target_link_libraries(visual_ui_pixels_test PRIVATE visual_ui)
target_include_directories(visual_ui_pixels_test PRIVATE "${VULKAN_INCLUDE_DIR}")
target_compile_options(visual_ui_pixels_test PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
add_dependencies(visual_ui_pixels_test visual_ui_spirv_header)
add_test(NAME visual_ui_pixels_test COMMAND visual_ui_pixels_test)

# 字体自检：真设备与真字形图集，但不开窗口、不挂图层，断言没预缓存的字抛错、按字号隔离、
# 增删查、度量与行高、字距、平面外码点与缺字，以及图集淘汰后空白字形仍然可用
# Font self check: a real device and real glyph atlases, still with no window and no layer, asserting
# the warm-then-draw contract, per-size caches, add/remove/query, metrics, kerning, astral and missing
# glyphs, and that blank glyphs survive atlas eviction
add_executable(visual_ui_font_test test_font.cpp)
target_link_libraries(visual_ui_font_test PRIVATE visual_ui)
target_compile_options(visual_ui_font_test PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
add_dependencies(visual_ui_font_test visual_ui_spirv_header)
add_test(NAME visual_ui_font_test COMMAND visual_ui_font_test)

# 文字像素：真字形、真帧、真读回；断言对齐落点、行距分段、圆角描边颜色，以及两条契约
# （缺字形抛 UsageError 后帧可重开、Renderer 比 context 活得久）
# Text pixels: real glyphs, a real frame and a real readback; asserts alignment, line spacing and rounded
# outline colours, plus the two contract fixes (a missing glyph leaves the frame abortable and a Renderer
# may outlive its context)
add_executable(visual_ui_text_pixels_test test_text_pixels.cpp)
target_link_libraries(visual_ui_text_pixels_test PRIVATE visual_ui)
target_include_directories(visual_ui_text_pixels_test PRIVATE "${VULKAN_INCLUDE_DIR}")
target_compile_options(visual_ui_text_pixels_test PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
add_dependencies(visual_ui_text_pixels_test visual_ui_spirv_header)
add_test(NAME visual_ui_text_pixels_test COMMAND visual_ui_text_pixels_test)
