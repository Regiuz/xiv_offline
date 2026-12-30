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
add_executable(XIV_OFFLINE WIN32 main.cpp launcher/launcher.rc
  ${backends}/RmlUi_Backend_Win32_GL2.cpp
  ${backends}/RmlUi_Platform_Win32.cpp
  ${backends}/RmlUi_Renderer_GL2.cpp)
set_source_files_properties(launcher/launcher.rc PROPERTIES
  OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/launcher/mooglenyan.ico")
target_include_directories(XIV_OFFLINE PRIVATE ${backends} launcher "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_definitions(XIV_OFFLINE PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
target_compile_options(XIV_OFFLINE PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
target_link_libraries(XIV_OFFLINE PRIVATE zipatch RmlUi::Core opengl32 shell32 ole32 comdlg32)
set(XIV_LAUNCHER_OUTPUT "${CMAKE_SOURCE_DIR}" CACHE PATH "Launcher executable directory")
set_target_properties(XIV_OFFLINE PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${XIV_LAUNCHER_OUTPUT}")

# Portable service manager for Wine. Keep the CRT in the standalone setup helper.
add_executable(XIV_worker launcher/native_main.cpp launcher/native_system.cpp
  launcher/benchmark.cpp launcher/benchmark_capture.cpp launcher/benchmark_window.cpp
  launcher/native_config.cpp launcher/native_database.cpp launcher/native_navigation.cpp
  launcher/native_plan.cpp launcher/native_patch.cpp launcher/native_http.cpp launcher/native_updates.cpp
  launcher/native_signature.cpp launcher/native_maintenance.cpp)
# Pin the same release key in the helper as the Windows updater uses.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/launcher/release-public.xml")
file(READ launcher/release-public.xml XIV_KEY_XML)
foreach(component Modulus Exponent)
  if(NOT XIV_KEY_XML MATCHES "<${component}>([A-Za-z0-9+/=]+)</${component}>")
    message(FATAL_ERROR "Missing release key ${component}")
  endif()
  target_compile_definitions(XIV_worker PRIVATE "XIV_KEY_${component}=\"${CMAKE_MATCH_1}\"")
endforeach()
target_include_directories(XIV_worker PRIVATE server/Sapphire/deps/nlohmann/include)
# Use the bundled JSON library's symmetric comparisons in the whole worker.
# MSVC 19.44 rejects its C++20 reversed string/JSON operator in patch preflight (C7692).
if(MSVC)
  target_compile_definitions(XIV_worker PRIVATE JSON_HAS_THREE_WAY_COMPARISON=0)
endif()
target_compile_definitions(XIV_worker PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE _WIN32_WINNT=0x0601)
target_compile_options(XIV_worker PRIVATE /utf-8 /bigobj)
target_link_libraries(XIV_worker PRIVATE ws2_32 iphlpapi bcrypt crypt32 winhttp shell32 user32 advapi32 pdh gdi32)
set_target_properties(XIV_worker PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
  RUNTIME_OUTPUT_DIRECTORY "${XIV_LAUNCHER_OUTPUT}/launcher")
# Windows UI testing only. The standalone worker used by backup/restore
# must not depend on this library until a retail benchmark is requested.
add_library(XIV_benchmark_window MODULE launcher/benchmark_activation.cpp)
target_link_libraries(XIV_benchmark_window PRIVATE user32)
set_target_properties(XIV_benchmark_window PROPERTIES PREFIX ""
  MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
  RUNTIME_OUTPUT_DIRECTORY "${XIV_LAUNCHER_OUTPUT}/launcher"
  LIBRARY_OUTPUT_DIRECTORY "${XIV_LAUNCHER_OUTPUT}/launcher")
add_dependencies(XIV_worker XIV_benchmark_window)
add_dependencies(XIV_OFFLINE XIV_worker)
