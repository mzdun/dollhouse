# Copyright (c) 2026 Marcin Zdun
# This file is licensed under MIT license (see LICENSE for details)

set(SRCS
    include/pyxel/app/application.hpp
    include/pyxel/app/backends.hpp
    include/pyxel/app/claim.hpp
    include/pyxel/app/driver.hpp
    include/pyxel/app/event.hpp
    include/pyxel/app/file_type.hpp
    include/pyxel/app/main_impl.hpp
    include/pyxel/app/settings.hpp
    include/pyxel/app/window.hpp
    include/pyxel/camera.hpp
    include/pyxel/free_flight.hpp
    include/pyxel/handles.hpp
    include/pyxel/handoff.hpp
    include/pyxel/input/bindings.hpp
    include/pyxel/input/codes.hpp
    include/pyxel/orbit.hpp
    include/pyxel/scene.hpp
    include/pyxel/sky.hpp
    include/pyxel/sky_builder.hpp
    include/pyxel/sun.hpp
    include/pyxel/task_thread.hpp
    include/pyxel/watcher.hpp

    src/application.cpp
    src/bindings.cpp
    src/camera.cpp
    src/claim.cpp
    src/claim.hpp
    src/free_flight.cpp
    src/orbit.cpp
    src/scene.cpp
    src/sky.cpp
    src/sky_builder.cpp
    src/settings.cpp
    src/sun.cpp
    src/task_thread.cpp
    src/notifier.hpp
    src/watcher.cpp
    src/window.cpp
)

if (WIN32)
    list(APPEND SRCS
        src/claim_win32.cpp
        src/file_type_win32.cpp
        src/notifier_win32.cpp
    )
elseif (LINUX)
    list(APPEND SRCS
        src/claim_linux.cpp
        src/file_descriptor.hpp
        src/file_type_none.cpp
        src/notifier_inotify.cpp
    )
else()
    list(APPEND SRCS
        src/claim_none.cpp
        src/file_type_none.cpp
        src/notifier_poll.cpp
    )
endif()

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SRCS})

add_library(pyxel-engine ${SRCS})

target_compile_options(pyxel-engine PRIVATE ${DOLLHOUSE_ADDITIONAL_COMPILE_FLAGS})
target_link_options(pyxel-engine PUBLIC ${DOLLHOUSE_ADDITIONAL_LINK_FLAGS})
target_include_directories(pyxel-engine
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(pyxel-engine PUBLIC pyxel-io mbits::args)
if (WIN32)
    # the registry and the shell, for register_file_type()
    target_link_libraries(pyxel-engine PRIVATE advapi32 shell32)
endif()

# #################################################################
# #  TESTING
# #################################################################
if(DOLLHOUSE_TESTING)
    set(TEST_SRCS
        tests/bindings.test.cpp
        tests/camera.test.cpp
        tests/claim.test.cpp
        tests/file_type.test.cpp
        tests/fakes.hpp
        tests/handles.test.cpp
        tests/handoff.test.cpp
        tests/loop.test.cpp
        tests/notifier.test.cpp
        tests/free_flight.test.cpp
        tests/orbit.test.cpp
        tests/scene.test.cpp
        tests/settings.test.cpp
        tests/sky.test.cpp
        tests/sky_builder.test.cpp
        tests/sun.test.cpp
        tests/task_thread.test.cpp
        tests/watcher.test.cpp
        tests/window.test.cpp
    )
    if (LINUX)
        list(APPEND TEST_SRCS tests/file_descriptor.test.cpp)
    endif()
    source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/tests FILES ${TEST_SRCS})

    add_project_test(pyxel-engine ${TEST_SRCS})
    target_include_directories(pyxel-engine-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(pyxel-engine-test PUBLIC pyxel-engine GTest::gmock_main)

    add_test(NAME pyxel-engine COMMAND pyxel-engine-test "--gtest_output=xml:${TEST_REPORT_DIR}/pyxel-engine/${TEST_REPORT_FILE}")
endif()
