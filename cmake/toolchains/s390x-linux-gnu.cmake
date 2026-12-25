# Builds for Linux on s390x with Clang.
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR s390x)
set(CMAKE_CXX_COMPILER_TARGET s390x-linux-gnu)

# The oldest supported processor, as in lib/CodeGen/CodeGen.cpp.
# Set here and not with CMAKE_CXX_FLAGS_INIT, which would add CXXFLAGS from the
# environment: those are meant for the processor that Plang itself runs on.
set(CMAKE_CXX_FLAGS "-march=z196" CACHE STRING "Flags for every C++ file")

# CMake's checks of the compiler then need no libraries of the target.
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
