# libplang, the library that every compiled PL/I program is linked with. It is
# built once per target. The compiler looks for it next to itself, in
# ../lib/plang/PROCESSOR-linux-gnu/libplang.a.

find_program(PLANG_CLANGXX clang++ HINTS ${LLVM_TOOLS_BINARY_DIR} REQUIRED)
find_program(PLANG_AR llvm-ar HINTS ${LLVM_TOOLS_BINARY_DIR} REQUIRED)

set(sources console.cpp goto.cpp number.cpp print.cpp start.cpp text.cpp)

# No exceptions, type information or library objects: programs then need only
# the C library, and any C compiler can link them. GO TO out of a procedure needs
# unwind tables, which are not the default on s390x.
set(flags -std=c++20 -O2 -fPIC -Wall -Wextra -Werror -fno-exceptions -fno-rtti
    -funwind-tables)

# The oldest processor each target supports, where it is not Clang's default.
set(flags_s390x -march=z196)

set(archives)
foreach(target IN LISTS PLANG_TARGETS)
  set(objects)
  foreach(source IN LISTS sources)
    set(object ${CMAKE_CURRENT_BINARY_DIR}/${target}/${source}.o)
    add_custom_command(
      OUTPUT ${object}
      COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/${target}
      COMMAND ${PLANG_CLANGXX} --target=${target}-linux-gnu ${flags} ${flags_${target}}
              -c ${CMAKE_CURRENT_SOURCE_DIR}/${source} -o ${object}
      DEPENDS ${source} runtime.h
      VERBATIM)
    list(APPEND objects ${object})
  endforeach()
  set(directory ${PROJECT_BINARY_DIR}/lib/plang/${target}-linux-gnu)
  add_custom_command(
    OUTPUT ${directory}/libplang.a
    COMMAND ${CMAKE_COMMAND} -E make_directory ${directory}
    COMMAND ${CMAKE_COMMAND} -E rm -f ${directory}/libplang.a
    COMMAND ${PLANG_AR} rcs ${directory}/libplang.a ${objects}
    DEPENDS ${objects}
    VERBATIM)
  list(APPEND archives ${directory}/libplang.a)
endforeach()

add_custom_target(libplang ALL DEPENDS ${archives})
