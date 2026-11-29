# OUT is the generated header file. PAIRS holds array-name and SPIR-V path mappings joined by vertical bars.

if(NOT DEFINED OUT OR NOT DEFINED PAIRS)
    message(FATAL_ERROR "EmbedSpirv.cmake needs OUT and PAIRS")
endif()

file(WRITE "${OUT}"
    "// Embedded bytecode is generated at build time; the source files live in src/shaders\n"
    "#pragma once\n\n"
    "#include <cstddef>\n"
    "#include <cstdint>\n\n"
    "namespace vk_window_lib\n{\n")

string(REPLACE "|" ";" entries "${PAIRS}")
foreach(entry IN LISTS entries)
    string(REPLACE "=" ";" pair "${entry}")
    list(GET pair 0 name)
    list(GET pair 1 path)

    file(READ "${path}" hex HEX)
    string(REGEX REPLACE "(..)" "0x\\1," bytes "${hex}")

    # Align the embedded byte array to four bytes to meet Vulkan's SPIR-V read requirements.
    file(APPEND "${OUT}" "alignas(4) static constexpr unsigned char ${name}[] = {${bytes}};\n")
    file(APPEND "${OUT}" "static constexpr std::size_t ${name}_size = sizeof(${name});\n\n")
endforeach()

file(APPEND "${OUT}" "}\n")
