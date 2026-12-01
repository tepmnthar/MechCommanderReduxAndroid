# Android and its host-side tests use the same release version as Gradle.
# Works from a source archive without Git or the desktop .NET versioning tool.
file(READ "${REPO_DIR}/version.json" metadata)
string(JSON version GET "${metadata}" version)
if(NOT version MATCHES "^([0-9]+\\.[0-9]+\\.[0-9]+)(-preview\\.[0-9]+)?$")
  message(FATAL_ERROR "version.json must contain major.minor.patch with an optional -preview.N suffix")
endif()
set(numeric_version "${CMAKE_MATCH_1}")
set(commit "unknown")
find_program(GIT git)
if(GIT)
  execute_process(COMMAND "${GIT}" -C "${REPO_DIR}" rev-parse --short HEAD
    RESULT_VARIABLE result OUTPUT_VARIABLE revision OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(result EQUAL 0)
    set(commit "${revision}")
  endif()
endif()
string(REPLACE "." "," commas "${numeric_version}.0")
set(header "// Generated from version.json. Do not edit.
#pragma once
#define MC_VERSION \"${numeric_version}.0\"
#define MC_VERSION_COMMAS ${commas}
#define MC_VERSION_SEMVER \"${version}\"
#define MC_VERSION_COMMIT \"${commit}\"
")
if(EXISTS "${OUTPUT}")
  file(READ "${OUTPUT}" previous)
endif()
if(NOT previous STREQUAL header)
  file(WRITE "${OUTPUT}" "${header}")
endif()
message(STATUS "Mech Commander: Gold ${version} (${commit})")
