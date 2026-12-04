# Copyright (c) 2026 Marcin Zdun
# This file is licensed under MIT license (see LICENSE for details)

# cmake -DINPUT=<file> -DOUTPUT=<file.cpp> -DNAME=<namespace::name> -P embed.cmake
#
# Writes OUTPUT defining `std::string_view const NAME` with the bytes of
# INPUT. The bytes go into an array, as MSVC refuses string literals
# longer than 16 kB.

file(READ "${INPUT}" HEX_TEXT HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," BYTES "${HEX_TEXT}")
string(REGEX REPLACE "(0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,)" "\\1\n    " BYTES "${BYTES}")
string(REGEX MATCH "^(.*)::([^:]+)$" UNUSED "${NAME}")
set(NAMESPACE "${CMAKE_MATCH_1}")
set(VARIABLE "${CMAKE_MATCH_2}")
get_filename_component(INPUT_NAME "${INPUT}" NAME)

file(WRITE "${OUTPUT}.tmp" "// generated from ${INPUT_NAME}; do not edit

#include <string_view>

namespace ${NAMESPACE} {
    namespace {
        constexpr unsigned char bytes[] = {
    ${BYTES}0x00};
    }

    extern std::string_view const ${VARIABLE};
    std::string_view const ${VARIABLE}{reinterpret_cast<char const*>(bytes), sizeof(bytes) - 1};
}
")
file(COPY_FILE "${OUTPUT}.tmp" "${OUTPUT}" ONLY_IF_DIFFERENT)
file(REMOVE "${OUTPUT}.tmp")
