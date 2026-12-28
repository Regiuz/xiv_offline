cmake_minimum_required(VERSION 3.22)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
file(STRINGS VERSION XIV_VERSION LIMIT_COUNT 1)
if(NOT XIV_VERSION MATCHES "^[0-9]+[.][0-9]+[.][0-9]+$")
  message(FATAL_ERROR "VERSION must be major.minor.patch")
endif()
project(XIV_OFFLINE VERSION ${XIV_VERSION} LANGUAGES C CXX RC)
configure_file(launcher/version.h.in version.h @ONLY)
# Windows download marks are cleared only for launcher scripts whose bytes
# match this build. Reconfigure when scripts are added, removed or edited.
file(GLOB XIV_LAUNCHER_SCRIPTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/launcher/*.ps1")
set(XIV_SCRIPT_HASHES "")
foreach(script IN LISTS XIV_LAUNCHER_SCRIPTS)
  get_filename_component(name "${script}" NAME)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${script}")
  file(SHA256 "${script}" hash)
  string(APPEND XIV_SCRIPT_HASHES "  {L\"launcher/${name}\", \"${hash}\"},\n")
endforeach()
configure_file(launcher/script_hashes.h.in script_hashes.h @ONLY)
set(CMAKE_CXX_STANDARD 20)
set(BUILD_SHARED_LIBS OFF)
foreach(lib ZLIB BZIP2 PNG HARFBUZZ BROTLI)
  set(FT_DISABLE_${lib} ON CACHE BOOL "")
endforeach()
add_subdirectory(deps/freetype EXCLUDE_FROM_ALL)
add_library(Freetype::Freetype ALIAS freetype)
set(CMAKE_DISABLE_FIND_PACKAGE_Freetype TRUE)
add_subdirectory(deps/RmlUi EXCLUDE_FROM_ALL)
set(backends deps/RmlUi/Backends)
# Reuse Sapphire's vendored zlib without building or installing a DLL.
set(zlib_src server/Sapphire/deps/zlib)
add_library(zipatch STATIC launcher/zipatch.cpp
  ${zlib_src}/inflate.c ${zlib_src}/inffast.c ${zlib_src}/inftrees.c
  ${zlib_src}/zutil.c ${zlib_src}/adler32.c ${zlib_src}/crc32.c)
target_include_directories(zipatch PRIVATE ${zlib_src})
target_compile_definitions(zipatch PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
add_executable(XIV_OFFLINE WIN32 main.cpp launcher/launcher.rc launcher/palace_hud.cpp
  ${backends}/RmlUi_Backend_Win32_GL2.cpp
  ${backends}/RmlUi_Platform_Win32.cpp
  ${backends}/RmlUi_Renderer_GL2.cpp)
set_source_files_properties(launcher/launcher.rc PROPERTIES
  OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/launcher/mooglenyan.ico")
target_include_directories(XIV_OFFLINE PRIVATE ${backends} launcher "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_definitions(XIV_OFFLINE PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
target_compile_options(XIV_OFFLINE PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
target_link_libraries(XIV_OFFLINE PRIVATE zipatch RmlUi::Core opengl32 shell32 ole32 windowscodecs gdiplus)
set(XIV_LAUNCHER_OUTPUT "${CMAKE_SOURCE_DIR}" CACHE PATH "Launcher executable directory")
set_target_properties(XIV_OFFLINE PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${XIV_LAUNCHER_OUTPUT}")
