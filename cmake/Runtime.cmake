# Builds libplang, the project in runtime/, once for each of PLANG_TARGETS. The
# compiler looks for it next to itself, in
# ../lib/plang/PROCESSOR-linux-gnu/libplang.a.
include(ExternalProject)

find_program(PLANG_CLANGXX clang++ HINTS ${LLVM_TOOLS_BINARY_DIR} REQUIRED)
find_program(PLANG_AR llvm-ar HINTS ${LLVM_TOOLS_BINARY_DIR} REQUIRED)
find_program(PLANG_RANLIB llvm-ranlib HINTS ${LLVM_TOOLS_BINARY_DIR} REQUIRED)

add_custom_target(libplang ALL)
foreach(target IN LISTS PLANG_TARGETS)
  set(directory ${PROJECT_BINARY_DIR}/lib/plang/${target}-linux-gnu)
  ExternalProject_Add(libplang-${target}
    SOURCE_DIR ${PROJECT_SOURCE_DIR}/runtime
    BINARY_DIR ${PROJECT_BINARY_DIR}/runtime/${target}
    PREFIX ${PROJECT_BINARY_DIR}/runtime/${target}-steps
    CMAKE_ARGS
      -DCMAKE_TOOLCHAIN_FILE=${PROJECT_SOURCE_DIR}/cmake/toolchains/${target}-linux-gnu.cmake
      -DCMAKE_CXX_COMPILER=${PLANG_CLANGXX}
      -DCMAKE_AR=${PLANG_AR}
      -DCMAKE_RANLIB=${PLANG_RANLIB}
      -DCMAKE_ARCHIVE_OUTPUT_DIRECTORY=${directory}
    BUILD_ALWAYS ON  # so that changes in runtime/ are noticed
    BUILD_BYPRODUCTS ${directory}/libplang.a
    INSTALL_COMMAND "")
  add_dependencies(libplang libplang-${target})
endforeach()
