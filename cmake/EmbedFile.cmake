# Pretvara bilo koji fajl u C++ niz bajtova.
# Poziva se kao: cmake -DINPUT=fajl -DOUTPUT=izlaz.cpp -DNAME=ime -P EmbedFile.cmake

file(READ "${INPUT}" _hex HEX)
string(LENGTH "${_hex}" _hex_len)
math(EXPR _size "${_hex_len} / 2")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _bytes "${_hex}")
# Novi red svakih ~16 bajtova da fajl bude citljiv kompajleru i ljudima.
string(REGEX REPLACE "((0x[0-9a-f][0-9a-f],){16})" "\\1\n" _bytes "${_bytes}")

file(WRITE "${OUTPUT}"
"// Automatski generisano iz ${INPUT}. Ne mijenjati rucno.\n"
"#include <cstddef>\n"
"extern const unsigned char ${NAME}_data[] = {\n${_bytes}\n};\n"
"extern const std::size_t ${NAME}_size = ${_size};\n")
