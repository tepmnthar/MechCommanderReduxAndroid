cmake_minimum_required(VERSION 3.22)
project(MCGLocalization LANGUAGES C CXX)

add_library(mcg_localization STATIC src/Localization.cpp ../lib/miniz-3.0.2/miniz.c)
set_target_properties(mcg_localization PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO POSITION_INDEPENDENT_CODE ON)
target_include_directories(mcg_localization PUBLIC include PRIVATE third_party/json third_party/picosha2 ../lib/miniz-3.0.2)
if(MSVC)
    target_compile_options(mcg_localization PRIVATE /utf-8)
endif()

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    enable_testing()
    add_executable(localization_test tests/LocalizationTest.cpp)
    target_link_libraries(localization_test PRIVATE mcg_localization)
    target_include_directories(localization_test PRIVATE third_party/json third_party/picosha2 ../lib/miniz-3.0.2)
    target_compile_features(localization_test PRIVATE cxx_std_17)
    add_test(NAME localization COMMAND localization_test)
endif()
