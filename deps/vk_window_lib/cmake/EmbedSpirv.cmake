# OUT is the generated header file. ENTRIES maps array names to shader file names in SPV_DIR.

if(NOT DEFINED OUT OR NOT DEFINED SPV_DIR OR NOT DEFINED ENTRIES)
    message(FATAL_ERROR "EmbedSpirv.cmake needs OUT, SPV_DIR, and ENTRIES")
endif()

file(WRITE "${OUT}"
    "// Embedded bytecode is generated at build time; the source files live in src/vulkan/shaders\n"
    "#pragma once\n\n"
    "#include <cstddef>\n"
    "#include <cstdint>\n\n"
    "namespace vk_window_lib\n{\n")

foreach(entry IN LISTS ENTRIES)
    string(REPLACE "=" ";" pair "${entry}")
    list(GET pair 0 name)
    list(GET pair 1 name_with_extension)

    file(READ "${SPV_DIR}/${name_with_extension}.spv" hex HEX)
    string(REGEX REPLACE "(..)" "0x\\1," bytes "${hex}")

    # Align the embedded byte array to four bytes to meet Vulkan's SPIR-V read requirements.
    file(APPEND "${OUT}" "alignas(4) static constexpr unsigned char ${name}[] = {${bytes}};\n")
    file(APPEND "${OUT}" "static constexpr std::size_t ${name}_size = sizeof(${name});\n\n")
endforeach()

file(APPEND "${OUT}" "}\n")
