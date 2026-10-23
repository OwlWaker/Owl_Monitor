# 从 src/visual_ui_shaders.h 里把一份着色器的 GLSL 源码提取成一个临时文件，交给 glslc 编译
# Pull one shader's GLSL source out of src/visual_ui_shaders.h into a temporary file for glslc
#
# 变量：HEADER 源码头文件；NAME 着色器文件名（如 ui_shape.vert）；OUT 输出文件
# Variables: HEADER the source header; NAME the shader file name such as ui_shape.vert; OUT the output

if(NOT DEFINED HEADER OR NOT DEFINED NAME OR NOT DEFINED OUT)
    message(FATAL_ERROR "ExtractShaders.cmake needs HEADER, NAME and OUT")
endif()

# 定界符由文件名派生：点换成下划线，与 src/visual_ui_shaders.h 里的写法一致
# 不加任何前缀：C++ 规定 raw string 的定界符最多 16 个字符，IntelliSense 超限就不认这个 raw string、
# 转而把 GLSL 正文当 C++ 解析，于是整个文件报几百条错
# The delimiter comes from the file name, dots turning into underscores, matching src/visual_ui_shaders.h
# It carries no prefix: C++ allows no more than 16 characters in a raw string delimiter, and
# IntelliSense refuses a longer one, parsing the GLSL body as C++ instead and reporting hundreds
# of errors
string(REPLACE "." "_" delim "${NAME}")

file(READ "${HEADER}" content)

# CMake 正则里的 . 能跨行，而收尾的定界符在整份头文件里只出现一次，所以贪婪匹配不会串到别的着色器
# The . in a CMake regex spans lines and the closing delimiter appears exactly once in the whole header,
# so the greedy match cannot run into another shader
if(NOT content MATCHES "R\"${delim}\\((.*)\\)${delim}\"")
    message(FATAL_ERROR "Cannot find the ${NAME} block in ${HEADER}")
endif()

# 掐掉首尾空白：源码正文里的第一行必须就是 #version，前面不能留空行
# Trim the ends: the first line of the body has to be #version itself, with no blank line before it
string(STRIP "${CMAKE_MATCH_1}" body)

# 可选的公共 GLSL 段：注入到 #version 之后，免得同一组函数在每个着色器里各抄一份
# Optional shared GLSL chunk: injected after #version so helper functions are not copied per shader
if(COMMON)
    if(NOT content MATCHES "R\"${COMMON}\\((.*)\\)${COMMON}\"")
        message(FATAL_ERROR "Cannot find the ${COMMON} block in ${HEADER}")
    endif()
    string(STRIP "${CMAKE_MATCH_1}" common_body)
    string(REGEX REPLACE "^(#version[^\n\r]*\n)" "\\1\n${common_body}\n" body "${body}")
endif()

file(WRITE "${OUT}" "${body}\n")
