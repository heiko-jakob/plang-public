# libplang, the library that every compiled PL/I program is linked with.
#
# This is a project of its own, because CMake uses one compiler setup per
# project. cmake/Runtime.cmake builds it once for each target, with the files in
# cmake/toolchains.
cmake_minimum_required(VERSION 3.25)
project(libplang LANGUAGES CXX)

add_library(plang STATIC
  console.cpp
  goto.cpp
  number.cpp
  print.cpp
  start.cpp
  text.cpp)

set_target_properties(plang PROPERTIES
  CXX_STANDARD 20
  CXX_STANDARD_REQUIRED ON
  CXX_EXTENSIONS OFF
  POSITION_INDEPENDENT_CODE ON)

# No exceptions, type information or library objects: programs then need only
# the C library, and any C compiler can link them. GO TO out of a procedure needs
# unwind tables, which are not the default on s390x.
target_compile_options(plang PRIVATE
  -O2 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -funwind-tables)
