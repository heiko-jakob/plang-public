cmake_minimum_required(VERSION 3.25)
project(plang VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Plang is tied to one major release of LLVM, because its C++ interface changes
# with every release.
find_package(LLVM 23.1 REQUIRED CONFIG)
message(STATUS "LLVM ${LLVM_PACKAGE_VERSION} in ${LLVM_DIR}")

set(PLANG_TARGETS x86_64 aarch64 powerpc64le riscv64 s390x CACHE STRING
    "Processors to build the runtime library for")

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/bin)

separate_arguments(LLVM_DEFINITIONS_LIST NATIVE_COMMAND ${LLVM_DEFINITIONS})

add_subdirectory(lib)
include(cmake/Runtime.cmake)
add_subdirectory(tools/plang)
