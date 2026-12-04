# Copyright (c) 2026 Marcin Zdun
# This file is licensed under MIT license (see LICENSE for details)

set(SRCS
    include/plans/root_file.hpp

    src/root_file.cpp
)

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SRCS})

add_library(floor-plans ${SRCS})

target_compile_options(floor-plans PRIVATE ${DOLLHOUSE_ADDITIONAL_COMPILE_FLAGS})
target_link_options(floor-plans PUBLIC ${DOLLHOUSE_ADDITIONAL_LINK_FLAGS})
target_include_directories(floor-plans
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(floor-plans PUBLIC pyxel-engine)

# #################################################################
# #  TESTING
# #################################################################
if(DOLLHOUSE_TESTING)
    set(TEST_SRCS
        tests/root_file.test.cpp
    )
    source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/tests FILES ${TEST_SRCS})

    add_project_test(floor-plans ${TEST_SRCS})
    target_link_libraries(floor-plans-test PUBLIC floor-plans GTest::gmock_main)

    add_test(NAME floor-plans COMMAND floor-plans-test "--gtest_output=xml:${TEST_REPORT_DIR}/floor-plans/${TEST_REPORT_FILE}")
endif()
