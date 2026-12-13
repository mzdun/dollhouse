# Copyright (c) 2026 Marcin Zdun
# This file is licensed under MIT license (see LICENSE for details)

include(shaders)

add_imgui_binding(imgui-sdlgpu3 sdlgpu3 LINK SDL3::SDL3)

set(SRCS
    include/pyxel/sdl3/gpu/antialias_pass.hpp
    include/pyxel/sdl3/gpu/device.hpp
    include/pyxel/sdl3/gpu/imgui_pass.hpp
    include/pyxel/sdl3/gpu/imgui_stack.hpp
    include/pyxel/sdl3/gpu/renderer.hpp
    include/pyxel/sdl3/gpu/resource.hpp
    include/pyxel/sdl3/gpu/scene_pass.hpp
    include/pyxel/sdl3/gpu/temporal_pass.hpp
    include/pyxel/sdl3/gpu/tone_map_pass.hpp
    include/pyxel/sdl3/gpu/ui_overlay_pass.hpp

    src/antialias_pass.cpp
    src/compiled_shader.hpp
    src/device.cpp
    src/draw_order.cpp
    src/draw_order.hpp
    src/highlight_pass.cpp
    src/highlight_pass.hpp
    src/highlight_uniforms.hpp
    src/imgui_pass.cpp
    src/imgui_stack.cpp
    src/ltc_tables.cpp
    src/ltc_tables.hpp
    src/packed_model.cpp
    src/packed_model.hpp
    src/renderer.cpp
    src/scene_pass.cpp
    src/scene_uniforms.hpp
    src/shader.cpp
    src/shader.hpp
    src/temporal_pass.cpp
    src/temporal_uniforms.hpp
    src/tone_map_pass.cpp
    src/output_uniforms.hpp
    src/tone_map_uniforms.hpp
    src/ui_overlay_pass.cpp
)

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SRCS})

add_library(pyxel-sdl3-gpu ${SRCS})

# the notice of the tables of src/ltc_tables.cpp, which the binaries carry
install(FILES ${PROJECT_SOURCE_DIR}/data/licenses/ltc_code.txt DESTINATION share/doc/dollhouse/licenses)

add_shaders(pyxel-sdl3-gpu
    HEADER scene_shaders.hpp
    NAMESPACE pyxel::sdl3::gpu::shaders
    TYPE_HEADER compiled_shader.hpp
    SOURCES
        src/shaders/fullscreen.vert.hlsl
        src/shaders/fxaa.frag.hlsl
        src/shaders/mask.frag.hlsl
        src/shaders/mask.vert.hlsl
        src/shaders/outline.frag.hlsl
        src/shaders/scene.frag.hlsl
        src/shaders/scene.vert.hlsl
        src/shaders/sky.frag.hlsl
        src/shaders/sky.vert.hlsl
        src/shaders/taa.frag.hlsl
        src/shaders/tone_map.frag.hlsl
        src/shaders/ui_overlay.frag.hlsl
    INCLUDES
        src/shaders/area_light.hlsli
        src/shaders/brdf.hlsli
        src/shaders/output.hlsli
        src/shaders/scene.hlsli
        src/shaders/sky.hlsli
        src/shaders/tone_map.hlsli
)

target_compile_options(pyxel-sdl3-gpu PRIVATE ${DOLLHOUSE_ADDITIONAL_COMPILE_FLAGS})
target_link_options(pyxel-sdl3-gpu PUBLIC ${DOLLHOUSE_ADDITIONAL_LINK_FLAGS})
target_include_directories(pyxel-sdl3-gpu
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(pyxel-sdl3-gpu PUBLIC pyxel-sdl3 pyxel-ui imgui-sdlgpu3)
set_target_properties(pyxel-sdl3-gpu PROPERTIES FOLDER libs/backends)

# #################################################################
# #  TESTING
# #################################################################
if(DOLLHOUSE_TESTING)
    set(TEST_SRCS
        tests/draw_order.test.cpp
        tests/packed_model.test.cpp
        tests/resource.test.cpp
        tests/shaders.test.cpp
    )
    source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/tests FILES ${TEST_SRCS})

    add_project_test(pyxel-sdl3-gpu ${TEST_SRCS})
    target_include_directories(pyxel-sdl3-gpu-test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_BINARY_DIR}/shaders
    )
    target_link_libraries(pyxel-sdl3-gpu-test PUBLIC pyxel-sdl3-gpu GTest::gmock_main)

    add_test(NAME pyxel-sdl3-gpu COMMAND pyxel-sdl3-gpu-test "--gtest_output=xml:${TEST_REPORT_DIR}/pyxel-sdl3-gpu/${TEST_REPORT_FILE}")
endif()
