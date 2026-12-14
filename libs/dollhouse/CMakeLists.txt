# Copyright (c) 2026 Marcin Zdun
# This file is licensed under MIT license (see LICENSE for details)

set(SRCS
  src/application.cpp
  src/application.hpp
  src/controls.cpp
  src/controls.hpp
  src/crosshair.cpp
  src/crosshair.hpp
  src/loader.cpp
  src/loader.hpp
  src/main.cpp
  src/options.cpp
  src/options.hpp
  src/panels/camera.cpp
  src/panels/camera.hpp
  src/panels/gpu_perf.cpp
  src/panels/gpu_perf.hpp
  src/panels/log.cpp
  src/panels/log.hpp
  src/panels/sky.cpp
  src/panels/sky.hpp
)

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SRCS})

add_executable(dollhouse WIN32 ${SRCS})

# the file icon of the projects is 101, as house_document_icon in application.cpp
add_win32_icon(dollhouse "dollhouse.ico" "house-document.ico")
target_compile_options(dollhouse PRIVATE ${DOLLHOUSE_ADDITIONAL_COMPILE_FLAGS})
target_link_options(dollhouse PUBLIC ${DOLLHOUSE_ADDITIONAL_LINK_FLAGS})
target_include_directories(dollhouse PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(dollhouse floor-plans pyxel-sdl3-gpu pyxel-dialogs)
dollhouse_copy_asan_runtime(dollhouse)
set_target_properties(dollhouse PROPERTIES
  FOLDER apps
  VERSION ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
)

##################################################################
##  INSTALL
##################################################################

if (DOLLHOUSE_INSTALL)
  install(TARGETS dollhouse)
endif()
