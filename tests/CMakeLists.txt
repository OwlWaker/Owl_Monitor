set(OWL_TEST_WARNINGS -Wall -Wextra -Wpedantic -Wshadow)

add_executable(owl_monitor_tests test_owl_monitor.cpp)
target_compile_options(owl_monitor_tests PRIVATE ${OWL_TEST_WARNINGS})
target_link_libraries(owl_monitor_tests PRIVATE owl_monitor_app)
add_test(NAME owl_monitor_tests COMMAND owl_monitor_tests)

add_executable(owl_monitor_input_tests test_input.cpp)
target_compile_options(owl_monitor_input_tests PRIVATE ${OWL_TEST_WARNINGS})
target_link_libraries(owl_monitor_input_tests PRIVATE owl_monitor_app)
add_test(NAME owl_monitor_input_tests COMMAND owl_monitor_input_tests)

if(OWL_BUILD_GPU_TESTS)
    add_executable(owl_monitor_render_test render_smoke.cpp)
    target_compile_options(owl_monitor_render_test PRIVATE ${OWL_TEST_WARNINGS})
    target_link_libraries(owl_monitor_render_test PRIVATE owl_monitor_app)
    add_test(NAME owl_monitor_render_test COMMAND owl_monitor_render_test)
    set_tests_properties(owl_monitor_render_test PROPERTIES TIMEOUT 120)
endif()
