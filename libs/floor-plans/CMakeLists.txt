# Copyright (c) 2026 Marcin Zdun
# This file is licensed under MIT license (see LICENSE for details)

set(SRCS
    include/plans/blueprint.hpp
    include/plans/diagnostics.hpp
    include/plans/file_system.hpp
    include/plans/floor_layout.hpp
    include/plans/floor_plan.hpp
    include/plans/geometry.hpp
    include/plans/json_schema.hpp
    include/plans/materials.hpp
    include/plans/paths.hpp
    include/plans/placements.hpp
    include/plans/project.hpp
    include/plans/relief.hpp
    include/plans/room_faces.hpp
    include/plans/root_file.hpp
    include/plans/rough_model.hpp
    include/plans/settings.hpp
    include/plans/sky_box.hpp
    include/plans/values.hpp
    include/plans/verify.hpp
    include/plans/wall_faces.hpp
    include/plans/wall_references.hpp
    include/plans/wall_shapes.hpp
    include/plans/wiring.hpp

    src/blueprint.cpp
    src/diagnostics.cpp
    src/file_system.cpp
    src/floor_layout.cpp
    src/floor_plan.cpp
    src/house_schema.hpp
    src/json_schema.cpp
    src/materials.cpp
    src/paths.cpp
    src/placements.cpp
    src/project.cpp
    src/read.cpp
    src/read.hpp
    src/relief.cpp
    src/room_faces.cpp
    src/root_file.cpp
    src/rough_model.cpp
    src/settings.cpp
    src/sky_box.cpp
    src/strips.cpp
    src/strips.hpp
    src/verify.cpp
    src/wall_faces.cpp
    src/wall_references.cpp
    src/wall_shapes.cpp
    src/wiring.cpp
    src/yaml.cpp
    src/yaml.hpp
)

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SRCS})

# the JSON Schema of the project files, built into the library
set(HOUSE_SCHEMA ${PROJECT_SOURCE_DIR}/schemas/house.schema.json)
set(HOUSE_SCHEMA_CPP ${CMAKE_CURRENT_BINARY_DIR}/generated/house_schema.cpp)
add_custom_command(
    OUTPUT ${HOUSE_SCHEMA_CPP}
    COMMAND ${CMAKE_COMMAND}
        -DINPUT=${HOUSE_SCHEMA}
        -DOUTPUT=${HOUSE_SCHEMA_CPP}
        -DNAME=plans::schemas::house
        -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
    DEPENDS ${HOUSE_SCHEMA} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
    COMMENT "Embedding house.schema.json"
    VERBATIM
)
source_group(generated FILES ${HOUSE_SCHEMA_CPP})

add_library(floor-plans ${SRCS} ${HOUSE_SCHEMA_CPP})

target_compile_options(floor-plans PRIVATE ${DOLLHOUSE_ADDITIONAL_COMPILE_FLAGS})
target_link_options(floor-plans PUBLIC ${DOLLHOUSE_ADDITIONAL_LINK_FLAGS})
target_include_directories(floor-plans
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# the combined project hands out the nodes of rapidyaml
target_link_libraries(floor-plans PUBLIC pyxel-engine ryml::ryml)
target_link_libraries(floor-plans PRIVATE earcut_hpp::earcut_hpp Clipper2::clipper2)
set_target_properties(floor-plans PROPERTIES
    VERSION ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
)

# #################################################################
# #  TESTING
# #################################################################
if(DOLLHOUSE_TESTING)
    set(TEST_SRCS
        tests/blueprint.test.cpp
        tests/file_system.test.cpp
        tests/floor_plan.test.cpp
        tests/geometry.test.cpp
        tests/json_schema.test.cpp
        tests/materials.test.cpp
        tests/paths.test.cpp
        tests/placements.test.cpp
        tests/project.test.cpp
        tests/relief.test.cpp
        tests/room_faces.test.cpp
        tests/root_file.test.cpp
        tests/rough_model.test.cpp
        tests/settings.test.cpp
        tests/sky_box.test.cpp
        tests/strips.test.cpp
        tests/verify.test.cpp
        tests/wall_faces.test.cpp
        tests/wall_references.test.cpp
        tests/wall_shapes.test.cpp
        tests/wiring.test.cpp
    )
    source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/tests FILES ${TEST_SRCS})

    add_project_test(floor-plans ${TEST_SRCS})
    target_link_libraries(floor-plans-test PUBLIC floor-plans GTest::gmock_main)
    # the geometry of the strips is private to the library
    target_include_directories(floor-plans-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

    add_test(NAME floor-plans COMMAND floor-plans-test "--gtest_output=xml:${TEST_REPORT_DIR}/floor-plans/${TEST_REPORT_FILE}")
endif()
