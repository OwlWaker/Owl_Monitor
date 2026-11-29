# Export both static libraries so the installed package can resolve the GLFW target the main library links to.
install(TARGETS vk_window_lib glfw EXPORT vk_window_libTargets
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
install(EXPORT vk_window_libTargets NAMESPACE vk_window_lib::
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/vk_window_lib")
install(DIRECTORY "${PROJECT_SOURCE_DIR}/include/vk_window_lib"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
install(FILES "${PROJECT_SOURCE_DIR}/LICENSE"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/vk_window_lib")
install(FILES "${PROJECT_SOURCE_DIR}/deps/glfw/LICENSE.md"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/vk_window_lib"
    RENAME GLFW-LICENSE.md)
# Locate the exported targets relative to the installed config file so the install tree stays relocatable.
configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/vk_window_libConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/vk_window_libConfig.cmake"
    INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/vk_window_lib")
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/vk_window_libConfigVersion.cmake"
    VERSION "${PROJECT_VERSION}"
    COMPATIBILITY SameMajorVersion)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/vk_window_libConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/vk_window_libConfigVersion.cmake"
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/MoltenVK.cmake"
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/vk_window_lib")
