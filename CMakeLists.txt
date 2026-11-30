# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.16)
project(nexora-compress VERSION 0.1.0 LANGUAGES C)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(NEXORA_BUILD_TESTS "Build selected deterministic regression tests" OFF)
option(NEXORA_BUILD_EXAMPLES "Build the examples" OFF)
option(NEXORA_BUILD_BENCHMARKS "Build benchmarks (not run by default)" OFF)
option(NEXORA_BUILD_RESEARCH "Build historical experimental components and campaigns" OFF)

add_library(nexora_compress
  src/structural_compression.c
)
add_library(nexora::compress ALIAS nexora_compress)
add_library(structural_compression ALIAS nexora_compress)
set_target_properties(nexora_compress PROPERTIES EXPORT_NAME compress INTERFACE_NEXORA_LICENSE "Apache-2.0")
target_include_directories(nexora_compress
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_compile_features(nexora_compress PUBLIC c_std_11)
if(MSVC)
  target_compile_options(nexora_compress PRIVATE /W4 /WX)
else()
  target_compile_options(nexora_compress PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

if(NEXORA_BUILD_TESTS)
  include(CTest)
  if(BUILD_TESTING)
    add_executable(nexora_compress_test_test_structural_compression tests/test_structural_compression.c tests/reference_tree_codec.c)
    target_link_libraries(nexora_compress_test_test_structural_compression PRIVATE nexora_compress)
    if(MSVC)
      target_compile_options(nexora_compress_test_test_structural_compression PRIVATE /UNDEBUG /W4 /WX)
    else()
      target_compile_options(nexora_compress_test_test_structural_compression PRIVATE -UNDEBUG -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME nexora_compress_test_structural_compression COMMAND nexora_compress_test_test_structural_compression)
  endif()
endif()

if(NEXORA_BUILD_EXAMPLES)
  foreach(example minimal application_fixed_memory)
    add_executable(nexora_compress_example_${example} examples/${example}.c)
    target_link_libraries(nexora_compress_example_${example} PRIVATE nexora_compress)
  endforeach()
  if(NEXORA_BUILD_TESTS AND BUILD_TESTING)
    add_test(NAME nexora_compress_example_minimal COMMAND nexora_compress_example_minimal)
    add_test(NAME nexora_compress_example_application COMMAND nexora_compress_example_application_fixed_memory)
  endif()
endif()

if(NEXORA_BUILD_BENCHMARKS)
  add_executable(nexora_compress_benchmark bench/bench_structural_compression.c)
  target_link_libraries(nexora_compress_benchmark PRIVATE nexora_compress)
endif()

if(NEXORA_BUILD_RESEARCH)
  add_executable(nexora_compress_roundtrip_campaign tests/random_roundtrip.c tests/reference_tree_codec.c)
  add_executable(nexora_compress_corruption_campaign tests/corruption_campaign.c)
  target_link_libraries(nexora_compress_roundtrip_campaign PRIVATE nexora_compress)
  target_link_libraries(nexora_compress_corruption_campaign PRIVATE nexora_compress)
endif()

install(TARGETS nexora_compress
  EXPORT NEXORAcompressTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT NEXORAcompressTargets
  FILE nexora-compressTargets.cmake
  NAMESPACE nexora::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/nexora-compress
)
configure_package_config_file(
  cmake/nexora-compressConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/nexora-compressConfig.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/nexora-compress
)
write_basic_package_version_file(
  ${CMAKE_CURRENT_BINARY_DIR}/nexora-compressConfigVersion.cmake
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMajorVersion
)
install(FILES
  ${CMAKE_CURRENT_BINARY_DIR}/nexora-compressConfig.cmake
  ${CMAKE_CURRENT_BINARY_DIR}/nexora-compressConfigVersion.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/nexora-compress
)
