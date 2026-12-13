# Turns any file into a C++ byte array.
# Called as: cmake -DINPUT=file -DOUTPUT=out.cpp -DNAME=name -P EmbedFile.cmake

file(READ "${INPUT}" _hex HEX)
string(LENGTH "${_hex}" _hex_len)
math(EXPR _size "${_hex_len} / 2")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _bytes "${_hex}")
# A new line every ~16 bytes so the file stays readable for the compiler and for people.
string(REGEX REPLACE "((0x[0-9a-f][0-9a-f],){16})" "\\1\n" _bytes "${_bytes}")

file(WRITE "${OUTPUT}"
"// Generated automatically from ${INPUT}. Do not edit by hand.\n"
"#include <cstddef>\n"
"extern const unsigned char ${NAME}_data[] = {\n${_bytes}\n};\n"
"extern const std::size_t ${NAME}_size = ${_size};\n")
