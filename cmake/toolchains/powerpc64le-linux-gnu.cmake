# Builds for Linux on powerpc64le with Clang.
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR ppc64le)
set(CMAKE_CXX_COMPILER_TARGET powerpc64le-linux-gnu)

# POWER8, the oldest processor of little-endian Linux, as in
# lib/CodeGen/CodeGen.cpp.
# Set here and not with CMAKE_CXX_FLAGS_INIT, which would add CXXFLAGS from the
# environment: those are meant for the processor that Plang itself runs on.
set(CMAKE_CXX_FLAGS "-mcpu=power8" CACHE STRING "Flags for every C++ file")

# CMake's checks of the compiler then need no libraries of the target.
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
