cmake_minimum_required(VERSION 3.22)
project(MCReduxMobile LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
get_filename_component(MC_SRC "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(APP "${MC_SRC}/apps/MCRedux")
include("${MC_SRC}/mac/sources.cmake")

set(SDL_SHARED ${ANDROID} CACHE BOOL "" FORCE)
if(ANDROID)
  set(SDL_STATIC OFF CACHE BOOL "" FORCE)
else()
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
endif()
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
add_subdirectory("${MC_SRC}/lib/SDL-release-3.4.12" sdl EXCLUDE_FROM_ALL)

# This target uses the original CPU renderer and SDL texture presenter.
list(FILTER MCCORE_SOURCES EXCLUDE REGEX "/MCVulkan(Presenter|Renderer|Shaders)\\.cpp$")
add_library(MCCore STATIC ${MCCORE_SOURCES})
add_subdirectory("${MC_SRC}/localization" localization)
target_sources(MCCore PRIVATE "${MC_SRC}/lib/MCCore/gui/MCBitmapFont.cpp")
target_compile_definitions(MCCore PRIVATE MC_SOFTWARE_PRESENTATION_ONLY)
target_include_directories(MCCore PUBLIC "${MC_SRC}/lib/MCCore" "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${MC_SRC}/../version.json")
execute_process(COMMAND "${CMAKE_COMMAND}" "-DREPO_DIR=${MC_SRC}/.." "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/generated/MCVersion.h"
  -P "${CMAKE_CURRENT_SOURCE_DIR}/version.cmake" COMMAND_ERROR_IS_FATAL ANY)
target_compile_options(MCCore PUBLIC -ffp-contract=off -fsigned-char)
target_precompile_headers(MCCore PRIVATE "${MC_SRC}/lib/MCCore/stdafx.h")
target_link_libraries(MCCore PUBLIC SDL3::SDL3 mcg_localization)

if(ANDROID)
  add_library(mcg_localization_jni SHARED LocalizationBridge.cpp)
  target_include_directories(mcg_localization_jni PRIVATE "${MC_SRC}/localization/third_party/json")
  target_link_libraries(mcg_localization_jni PRIVATE mcg_localization)
  target_sources(MCCore PRIVATE AndroidFrameCounter.cpp)
  target_include_directories(MCCore PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
  # NDK r28's libc++ gates C++20 jthread and stop_token behind this option.
  target_compile_options(MCCore PUBLIC -fexperimental-library)
  add_library(main SHARED ${MCREDUX_SOURCES} TouchInput.cpp BattlefieldCommands.cpp BattlefieldBridge.cpp PortMenu.cpp)
  target_link_options(main PRIVATE
    "LINKER:--wrap=_ZN7MCInput12PumpMessagesEv"
    "LINKER:--wrap=_Z13UpdateDisplaybbibi"
    "LINKER:--wrap=_Z21MCHardwareCursorCarryR11MCGuiObjectRK6MCPane"
    "LINKER:--wrap=_ZN7MCInput12GetCursorPosEv"
    "LINKER:--wrap=_Z12ScrollScreenv")
  target_link_libraries(main PRIVATE MCCore)
else()
  set(MI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(MI_BUILD_OBJECT OFF CACHE BOOL "" FORCE)
  set(MI_BUILD_SHARED OFF CACHE BOOL "" FORCE)
  set(MI_OVERRIDE OFF CACHE BOOL "" FORCE)
  add_subdirectory("${MC_SRC}/lib/mimalloc-3.3.1" mimalloc EXCLUDE_FROM_ALL)
  target_link_libraries(MCCore PUBLIC mimalloc-static)
  set(TESTS "${APP}/tests")
  set(TEST_RUNTIME "${TESTS}/MCTest.cpp" "${TESTS}/TestGame.cpp"
    "${TESTS}/ScreenInput.cpp" "${TESTS}/fakes/MCManualClock.cpp" "${APP}/MCCrashTrace.cpp" "${APP}/MCConsole.cpp")
  add_executable(menu_smoke test/MenuSmoke.cpp ${TEST_RUNTIME})
  add_executable(localization_game_test test/LocalizationGameTest.cpp ${TEST_RUNTIME})
  add_executable(battlefield_input_test test/BattlefieldInputTest.cpp TouchInput.cpp BattlefieldCommands.cpp ${TEST_RUNTIME})
  foreach(target menu_smoke battlefield_input_test localization_game_test)
    target_include_directories(${target} PRIVATE "${APP}" "${TESTS}" "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(${target} PRIVATE MCCore)
  endforeach()
endif()
