# Copyright (c) 2026 Marcin Zdun
# This file is licensed under MIT license (see LICENSE for details)

set(SRCS
    include/plans/diagnostics.hpp
    include/plans/file_system.hpp
    include/plans/paths.hpp
    include/plans/project.hpp
    include/plans/root_file.hpp

    src/diagnostics.cpp
    src/file_system.cpp
    src/paths.cpp
    src/project.cpp
    src/root_file.cpp
    src/yaml.cpp
    src/yaml.hpp
)

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SRCS})

add_library(floor-plans ${SRCS})

target_compile_options(floor-plans PRIVATE ${DOLLHOUSE_ADDITIONAL_COMPILE_FLAGS})
target_link_options(floor-plans PUBLIC ${DOLLHOUSE_ADDITIONAL_LINK_FLAGS})
target_include_directories(floor-plans
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# the combined project hands out the nodes of rapidyaml
target_link_libraries(floor-plans PUBLIC pyxel-engine ryml::ryml)
set_target_properties(floor-plans PROPERTIES
    VERSION ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
)

# #################################################################
# #  TESTING
# #################################################################
if(DOLLHOUSE_TESTING)
    set(TEST_SRCS
        tests/file_system.test.cpp
        tests/paths.test.cpp
        tests/project.test.cpp
        tests/root_file.test.cpp
    )
    source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/tests FILES ${TEST_SRCS})

    add_project_test(floor-plans ${TEST_SRCS})
    target_link_libraries(floor-plans-test PUBLIC floor-plans GTest::gmock_main)

    add_test(NAME floor-plans COMMAND floor-plans-test "--gtest_output=xml:${TEST_REPORT_DIR}/floor-plans/${TEST_REPORT_FILE}")
endif()
