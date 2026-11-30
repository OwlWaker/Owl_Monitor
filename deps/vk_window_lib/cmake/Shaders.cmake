set(SHADER_SOURCE_DIR "${PROJECT_SOURCE_DIR}/src/vulkan/shaders")
set(SPV_DIR "${PROJECT_BINARY_DIR}/shaders")
file(MAKE_DIRECTORY "${SPV_DIR}")

# The left side of each equals sign is the C++ array name referenced by the Vulkan pipelines.
set(SHADER_ENTRIES
    "kShapeVertSpv=shape.vert"
    "kShapeFragSpv=shape.frag"
    "kCoverageVertSpv=coverage.vert"
    "kCoverageFragSpv=coverage.frag"
    "kFontVertSpv=text.vert"
    "kFontFragSpv=text.frag"
    "kTextureFragSpv=texture.frag")

set(SPV_OUTPUTS "")
foreach(entry IN LISTS SHADER_ENTRIES)
    string(REPLACE "=" ";" pair "${entry}")
    list(GET pair 1 file)
    set(glsl "${SHADER_SOURCE_DIR}/${file}")
    set(spv "${SPV_DIR}/${file}.spv")

    add_custom_command(
        OUTPUT "${spv}"
        COMMAND "${GLSLC_EXECUTABLE}" --target-env=vulkan1.1 "${glsl}" -o "${spv}"
        DEPENDS "${glsl}"
        COMMENT "Compiling ${file} to SPIR-V"
        VERBATIM)

    list(APPEND SPV_OUTPUTS "${spv}")
endforeach()

set(EMBED_HEADER "${PROJECT_BINARY_DIR}/vk_window_lib_spirv.h")
# Regenerate the private header when the SPIR-V files or the embedding script change.
add_custom_command(
    OUTPUT "${EMBED_HEADER}"
    COMMAND ${CMAKE_COMMAND} "-DOUT=${EMBED_HEADER}" "-DSPV_DIR=${SPV_DIR}" "-DENTRIES=${SHADER_ENTRIES}"
            -P "${PROJECT_SOURCE_DIR}/cmake/EmbedSpirv.cmake"
    DEPENDS ${SPV_OUTPUTS} "${PROJECT_SOURCE_DIR}/cmake/EmbedSpirv.cmake"
    COMMENT "Embedding the SPIR-V into vk_window_lib_spirv.h"
    VERBATIM)

