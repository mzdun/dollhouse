# Copyright (c) 2026 Marcin Zdun
# This file is licensed under MIT license (see LICENSE for details)

set(SRCS
    include/pyxel/sdl3/handles.hpp
    include/pyxel/sdl3/platform.hpp
    include/pyxel/sdl3/window.hpp

    src/font_lookup.cpp
    src/font_lookup.hpp
    src/platform.cpp
    src/system_font.hpp
    src/translate.cpp
    src/translate.hpp
    src/window.cpp
)

if (WIN32)
    list(APPEND SRCS src/system_font_win32.cpp)
elseif (LINUX)
    list(APPEND SRCS src/system_font_linux.cpp)
else()
    list(APPEND SRCS src/system_font_none.cpp)
endif()

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SRCS})

add_library(pyxel-sdl3 ${SRCS})

target_compile_options(pyxel-sdl3 PRIVATE ${DOLLHOUSE_ADDITIONAL_COMPILE_FLAGS})
target_link_options(pyxel-sdl3 PUBLIC ${DOLLHOUSE_ADDITIONAL_LINK_FLAGS})
target_include_directories(pyxel-sdl3
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(pyxel-sdl3 PUBLIC pyxel-engine SDL3::SDL3 PRIVATE ${CMAKE_DL_LIBS})
set_target_properties(pyxel-sdl3 PROPERTIES FOLDER libs/backends)

# #################################################################
# #  TESTING
# #################################################################
if(DOLLHOUSE_TESTING)
    set(TEST_SRCS
        tests/font_lookup.test.cpp
        tests/platform.test.cpp
        tests/translate.test.cpp
    )
    source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/tests FILES ${TEST_SRCS})

    add_project_test(pyxel-sdl3 ${TEST_SRCS})
    target_include_directories(pyxel-sdl3-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(pyxel-sdl3-test PUBLIC pyxel-sdl3 GTest::gmock_main)

    add_test(NAME pyxel-sdl3 COMMAND pyxel-sdl3-test "--gtest_output=xml:${TEST_REPORT_DIR}/pyxel-sdl3/${TEST_REPORT_FILE}")
endif()
