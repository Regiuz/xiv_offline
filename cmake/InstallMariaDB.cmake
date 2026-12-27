cmake_minimum_required(VERSION 3.22)

get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(runtime "${root}/runtime/mariadb")
set(version "11.4.14")
set(package "mariadb-${version}-winx64")
set(url "https://archive.mariadb.org/mariadb-${version}/winx64-packages/${package}.zip")
# From winx64-packages/sha256sums.txt in the same MariaDB release.
set(sha256 "9d9b410eb7b65f6616f29d933d76ee90cf7af4ba179a2d437e0f09f5bf6650df")

function(check_runtime directory result)
  foreach(path IN ITEMS
      include/mysql/mysql.h lib/libmariadb.lib lib/libmariadb.dll
      bin/mariadbd.exe bin/mariadb.exe bin/mariadb-install-db.exe bin/mariadb-dump.exe
      bin/server.dll bin/zlib1.dll bin/mysqld.exe
      share/english/errmsg.sys share/mariadb_system_tables.sql)
    if(NOT EXISTS "${directory}/${path}" OR IS_DIRECTORY "${directory}/${path}")
      set(${result} "${path}" PARENT_SCOPE)
      return()
    endif()
    file(SIZE "${directory}/${path}" size)
    if(size EQUAL 0)
      set(${result} "${path}" PARENT_SCOPE)
      return()
    endif()
  endforeach()
  set(${result} "" PARENT_SCOPE)
endfunction()

file(MAKE_DIRECTORY "${root}/runtime")
file(LOCK "${root}/runtime/mariadb.lock" TIMEOUT 300)
check_runtime("${runtime}" missing)
if(NOT missing)
  message(STATUS "Using existing portable MariaDB in ${runtime}")
  return()
endif()

# EXPECTED_HASH also lets disconnected builds reuse a verified local ZIP.
set(cache "${root}/build/downloads")
file(MAKE_DIRECTORY "${cache}")
message(STATUS "Missing ${missing}. Preparing portable MariaDB ${version} x64")
message(STATUS "Checking ${cache}/${package}.zip or downloading from ${url}")
file(DOWNLOAD "${url}" "${cache}/${package}.zip"
     EXPECTED_HASH "SHA256=${sha256}" TLS_VERIFY ON
     SHOW_PROGRESS TIMEOUT 600 INACTIVITY_TIMEOUT 60)

# Extract only the distribution files. The launcher owns local/database.
string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef suffix)
set(stage "${root}/runtime/.mariadb-${suffix}")
if(EXISTS "${stage}" OR IS_SYMLINK "${stage}")
  message(FATAL_ERROR "MariaDB staging path already exists: ${stage}")
endif()
message(STATUS "Extracting and checking portable MariaDB")
file(ARCHIVE_EXTRACT INPUT "${cache}/${package}.zip" DESTINATION "${stage}"
     PATTERNS "${package}/bin/*" "${package}/include/*" "${package}/lib/*" "${package}/share/*"
              "${package}/COPYING" "${package}/CREDITS" "${package}/README.md" "${package}/THIRDPARTY")
check_runtime("${stage}/${package}" missing)
if(missing)
  message(FATAL_ERROR "MariaDB archive is missing ${missing}. Existing runtime preserved.")
endif()

# Only replace an incomplete directory once the new files are ready.
if(EXISTS "${runtime}")
  set(backup "${root}/runtime/mariadb-backup-${suffix}")
  file(RENAME "${runtime}" "${backup}" NO_REPLACE)
  message(STATUS "Preserved incomplete runtime at ${backup}")
endif()
file(RENAME "${stage}/${package}" "${runtime}" RESULT installed)
if(NOT installed STREQUAL "0")
  if(DEFINED backup)
    file(RENAME "${backup}" "${runtime}")
  endif()
  message(FATAL_ERROR "Cannot install portable MariaDB: ${installed}")
endif()
file(REMOVE_RECURSE "${stage}")
message(STATUS "Installed portable MariaDB ${version} x64 in ${runtime}")
