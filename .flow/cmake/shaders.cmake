# Copyright (c) 2026 Marcin Zdun
# This file is licensed under MIT license (see LICENSE for details)

# The HLSL shaders are compiled by DXC, the DirectX Shader Compiler, into
# SPIR-V (Vulkan) and DXIL (Direct3D 12), and the results are built into the
# library as byte arrays (see add_shaders below).
#
# DXC comes from a release of microsoft/DirectXShaderCompiler, downloaded on
# the first configure; set DOLLHOUSE_DXC to an installed dxc to use that one
# instead. The installed dxc must be able to output SPIR-V: the one from the
# Windows SDK cannot, the ones from the releases and the Vulkan SDK can.
#
# v1.8.2505.1 is the newest release, whose Linux build runs on Ubuntu 22.04:
# the later ones need glibc 2.38.

set(DOLLHOUSE_DXC "" CACHE FILEPATH "DXC to compile the shaders with, instead of the downloaded release")
# shared by the build trees under build/, so the archive is downloaded once
set(DOLLHOUSE_DOWNLOADS_DIR "${PROJECT_SOURCE_DIR}/build/downloads" CACHE PATH "Where the downloaded archives are kept")

# download_archive(<url> <sha256> <path>)
#   leaves the file at <path>, downloading it unless it is there already
#   with the right hash; a download cut halfway (a TLS error, a dropped
#   connection) is tried again, a few times
function(download_archive URL HASH PATH)
  if (EXISTS "${PATH}")
    file(SHA256 "${PATH}" actual)
    if (actual STREQUAL HASH)
      return()
    endif()
    file(REMOVE "${PATH}")
  endif()

  get_filename_component(name "${PATH}" NAME)
  string(RANDOM LENGTH 8 suffix)
  # another configure may be downloading the same file; each writes its
  # own part and renames it, which replaces the file in one step
  set(part "${PATH}.${suffix}.part")
  set(attempts 4)
  foreach(attempt RANGE 1 ${attempts})
    message(STATUS "Downloading ${name} (attempt ${attempt} of ${attempts})")
    # the hash is checked here, not with EXPECTED_HASH, which would end
    # the configure on a damaged file instead of trying again
    file(DOWNLOAD "${URL}" "${part}" TLS_VERIFY ON STATUS status)
    list(GET status 0 code)
    list(GET status 1 reason)
    if (code EQUAL 0)
      file(SHA256 "${part}" actual)
      if (actual STREQUAL HASH)
        file(RENAME "${part}" "${PATH}")
        return()
      endif()
      set(reason "SHA256 is ${actual}, expected ${HASH}")
    endif()
    message(STATUS "Downloading ${name} failed: ${reason}")
    file(REMOVE "${part}")
  endforeach()
  message(FATAL_ERROR "Cannot download ${URL}; try again, or set DOLLHOUSE_DXC to an installed dxc")
endfunction()

if (NOT DOLLHOUSE_DXC)
  set(DXC_VERSION 1.8.2505.1)
  set(DXC_RELEASE "https://github.com/microsoft/DirectXShaderCompiler/releases/download/v${DXC_VERSION}")
  if (CMAKE_HOST_WIN32)
    set(DXC_ARCHIVE dxc_2025_07_14.zip)
    set(DXC_HASH 9ad895a6b039e3a8f8c22a1009f866800b840a74b50db9218d13319e215ea8a4)
    set(DXC_PROGRAM bin/x64/dxc.exe)
  elseif (CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_HOST_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
    set(DXC_ARCHIVE linux_dxc_2025_07_14.x86_64.tar.gz)
    set(DXC_HASH f2213da1fc99dc8778c8823078e16ba97c7f80f86a1d4520ab1adf4b462bc48c)
    # finds its libdxcompiler.so in ../lib on its own
    set(DXC_PROGRAM bin/dxc)
  else()
    message(FATAL_ERROR "No DXC release for ${CMAKE_HOST_SYSTEM_NAME} on ${CMAKE_HOST_SYSTEM_PROCESSOR}; set DOLLHOUSE_DXC to an installed dxc")
  endif()

  set(archive "${DOLLHOUSE_DOWNLOADS_DIR}/${DXC_ARCHIVE}")
  # each build tree unpacks its own copy; the stamp names the archive, so a
  # new release, or an unpacking cut halfway, is unpacked again
  set(dxc_dir "${CMAKE_BINARY_DIR}/_deps/dxc-${DXC_VERSION}")
  set(stamp "${dxc_dir}/.unpacked")
  if (NOT EXISTS "${stamp}")
    download_archive("${DXC_RELEASE}/${DXC_ARCHIVE}" ${DXC_HASH} "${archive}")
    file(REMOVE_RECURSE "${dxc_dir}")
    file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${dxc_dir}")
    file(WRITE "${stamp}" "${DXC_ARCHIVE}\n")
  endif()
  set(DXC_EXECUTABLE "${dxc_dir}/${DXC_PROGRAM}")
else()
  set(DXC_EXECUTABLE "${DOLLHOUSE_DXC}")
endif()

if (NOT EXISTS "${DXC_EXECUTABLE}")
  message(FATAL_ERROR "DXC not found at ${DXC_EXECUTABLE}")
endif()
message(STATUS "Shader compiler: ${DXC_EXECUTABLE}")

set(DOLLHOUSE_EMBED_SHADERS_SCRIPT "${CMAKE_CURRENT_LIST_DIR}/embed_shaders.cmake")

# add_shaders(<target>
#             HEADER <name>.hpp
#             NAMESPACE <namespace>
#             TYPE_HEADER <header>
#             SOURCES <file>.<stage>.hlsl...
#             [INCLUDES <file>.hlsli...])
#
#   Compiles every source into SPIR-V and DXIL, and adds a generated .cpp to
#   the target, holding the results as byte arrays, together with <name>.hpp
#   declaring them. For a.vert.hlsl, the header declares
#
#     namespace <namespace> { extern compiled_shader const a_vert; }
#
#   with compiled_shader { std::span<std::uint8_t const> spirv, dxil; }
#   declared by TYPE_HEADER, which <name>.hpp includes.
#
#   The stage is the second-to-last extension: vert or frag. Every source is
#   compiled from its `main`, and is compiled again when any of the INCLUDES
#   changes. The sources and the includes are listed in the target for the
#   IDEs, kept away from the HLSL compiler of Visual Studio.
function(add_shaders TARGET)
  cmake_parse_arguments(PARSE_ARGV 1 SH "" "HEADER;NAMESPACE;TYPE_HEADER" "SOURCES;INCLUDES")
  foreach(arg HEADER NAMESPACE TYPE_HEADER SOURCES)
    if (NOT SH_${arg})
      message(FATAL_ERROR "add_shaders(${TARGET}): ${arg} is missing")
    endif()
  endforeach()

  set(out_dir "${CMAKE_CURRENT_BINARY_DIR}/shaders")
  get_filename_component(header_stem "${SH_HEADER}" NAME_WE)
  set(header "${out_dir}/${SH_HEADER}")
  set(source "${out_dir}/${header_stem}.cpp")
  set(manifest "${out_dir}/${header_stem}.manifest")

  set(includes)
  foreach(file ${SH_INCLUDES})
    list(APPEND includes "${CMAKE_CURRENT_SOURCE_DIR}/${file}")
  endforeach()

  set(names)
  set(blobs)
  set(manifest_content)
  foreach(file ${SH_SOURCES})
    set(input "${CMAKE_CURRENT_SOURCE_DIR}/${file}")
    get_filename_component(file_name "${file}" NAME)
    if (NOT file_name MATCHES "^(.+)\\.(vert|frag)\\.hlsl$")
      message(FATAL_ERROR "add_shaders(${TARGET}): ${file} is not <name>.vert.hlsl or <name>.frag.hlsl")
    endif()
    set(stem "${CMAKE_MATCH_1}.${CMAKE_MATCH_2}")
    string(MAKE_C_IDENTIFIER "${stem}" name)
    if (CMAKE_MATCH_2 STREQUAL "vert")
      set(profile vs_6_0)
    else()
      set(profile ps_6_0)
    endif()

    set(spirv "${out_dir}/${stem}.spv")
    set(dxil "${out_dir}/${stem}.dxil")
    add_custom_command(
      OUTPUT "${spirv}"
      COMMAND "${DXC_EXECUTABLE}" -nologo -WX -T ${profile} -E main -spirv -Fo "${spirv}" "${input}"
      DEPENDS "${input}" ${includes}
      COMMENT "Compiling ${file} to SPIR-V"
      VERBATIM
    )
    add_custom_command(
      OUTPUT "${dxil}"
      COMMAND "${DXC_EXECUTABLE}" -nologo -WX -T ${profile} -E main -Fo "${dxil}" "${input}"
      DEPENDS "${input}" ${includes}
      COMMENT "Compiling ${file} to DXIL"
      VERBATIM
    )

    list(APPEND names "${name}")
    list(APPEND blobs "${spirv}" "${dxil}")
    string(APPEND manifest_content "${name}\n${spirv}\n${dxil}\n")
  endforeach()

  # the header depends on the names only, so it is written while configuring
  set(declarations)
  foreach(name ${names})
    string(APPEND declarations "\textern compiled_shader const ${name};\n")
  endforeach()
  file(CONFIGURE OUTPUT "${header}" CONTENT "// This file was autogenerated by add_shaders(). Do not edit.

#pragma once

#include \"${SH_TYPE_HEADER}\"

namespace ${SH_NAMESPACE} {
${declarations}}  // namespace ${SH_NAMESPACE}
" @ONLY)
  file(CONFIGURE OUTPUT "${manifest}" CONTENT "${manifest_content}" @ONLY)

  add_custom_command(
    OUTPUT "${source}"
    COMMAND "${CMAKE_COMMAND}"
      "-DMANIFEST=${manifest}"
      "-DOUTPUT=${source}"
      "-DHEADER=${SH_HEADER}"
      "-DNAMESPACE=${SH_NAMESPACE}"
      -P "${DOLLHOUSE_EMBED_SHADERS_SCRIPT}"
    DEPENDS ${blobs} "${manifest}" "${DOLLHOUSE_EMBED_SHADERS_SCRIPT}"
    COMMENT "Embedding the shaders of ${TARGET}"
    VERBATIM
  )

  set(listed ${SH_SOURCES} ${SH_INCLUDES})
  set_source_files_properties(${listed} PROPERTIES HEADER_FILE_ONLY ON)
  target_sources(${TARGET} PRIVATE ${listed} "${header}" "${source}")
  target_include_directories(${TARGET} PRIVATE "${out_dir}")
  source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${listed})
  source_group("Generated" FILES "${header}" "${source}")
endfunction()
