set(SHADER_SOURCE_DIR "${PROJECT_SOURCE_DIR}/src/shaders")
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
set(SHADER_PAIRS "")
foreach(entry IN LISTS SHADER_ENTRIES)
    string(REPLACE "=" ";" pair "${entry}")
    list(GET pair 0 name)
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
    list(APPEND SHADER_PAIRS "${name}=${spv}")
endforeach()

string(JOIN "|" SHADER_PAIRS ${SHADER_PAIRS})

set(EMBED_HEADER "${PROJECT_BINARY_DIR}/vk_window_lib_spirv.h")
# Regenerate the private header when the SPIR-V files or the embedding script change.
add_custom_command(
    OUTPUT "${EMBED_HEADER}"
    COMMAND ${CMAKE_COMMAND} "-DOUT=${EMBED_HEADER}" "-DPAIRS=${SHADER_PAIRS}"
            -P "${PROJECT_SOURCE_DIR}/cmake/EmbedSpirv.cmake"
    DEPENDS ${SPV_OUTPUTS} "${PROJECT_SOURCE_DIR}/cmake/EmbedSpirv.cmake"
    COMMENT "Embedding the SPIR-V into vk_window_lib_spirv.h"
    VERBATIM)

