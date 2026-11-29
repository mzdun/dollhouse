# Copyright (c) 2026 Marcin Zdun
# This file is licensed under MIT license (see LICENSE for details)

set(SRCS
  src/application.cpp
  src/application.hpp
  src/controls.cpp
  src/controls.hpp
  src/kept.cpp
  src/kept.hpp
  src/loader.cpp
  src/loader.hpp
  src/main.cpp
  src/moving_average.hpp
  src/options.cpp
  src/options.hpp
  src/panels/controls.cpp
  src/panels/controls.hpp
  src/panels/log.cpp
  src/panels/log.hpp
  src/panels/sun.cpp
  src/panels/sun.hpp
)

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SRCS})

add_executable(inspector WIN32 ${SRCS})

add_win32_icon(inspector "inspector.ico")
target_compile_options(inspector PRIVATE ${DOLLHOUSE_ADDITIONAL_COMPILE_FLAGS})
target_link_options(inspector PUBLIC ${DOLLHOUSE_ADDITIONAL_LINK_FLAGS})
target_include_directories(inspector PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(inspector pyxel-sdl3-gpu pyxel-dialogs)
dollhouse_copy_asan_runtime(inspector)
set_target_properties(inspector PROPERTIES
  FOLDER apps
  VERSION ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
)

##################################################################
##  INSTALL
##################################################################

if (DOLLHOUSE_INSTALL)
  install(TARGETS inspector)
endif()
