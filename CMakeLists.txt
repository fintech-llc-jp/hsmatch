cmake_minimum_required(VERSION 3.25)
project(hsmatch VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Strict warnings only when hsmatch is the top-level project, so a consumer using
# add_subdirectory/FetchContent is not broken by newer-compiler warnings.
if(PROJECT_IS_TOP_LEVEL)
  add_compile_options(-Wall -Wextra -Wpedantic -Werror)
endif()

# Where the sibling hsmsg checkout lives (used by the adapter target only).
set(HSMATCH_HSMSG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../hsmsg" CACHE PATH "hsmsg source directory")

add_library(hsmatch_core INTERFACE)
add_library(hsmatch::core ALIAS hsmatch_core)
target_include_directories(hsmatch_core INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(hsmatch_core INTERFACE cxx_std_20)

# Generated SBE codecs (committed) + the domain <-> SBE codec. Header-only.
add_library(hsmatch_schema INTERFACE)
add_library(hsmatch::schema ALIAS hsmatch_schema)
target_include_directories(hsmatch_schema SYSTEM INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/schema/generated/cpp>)
target_link_libraries(hsmatch_schema INTERFACE hsmatch::core)

if(PROJECT_IS_TOP_LEVEL)
  enable_testing()
  add_subdirectory(tests)
endif()
