# Builds for Linux on x86_64 with Clang.
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_CXX_COMPILER_TARGET x86_64-linux-gnu)

# Set here and not with CMAKE_CXX_FLAGS_INIT, which would add CXXFLAGS from the
# environment: those are meant for the processor that Plang itself runs on.
set(CMAKE_CXX_FLAGS "" CACHE STRING "Flags for every C++ file")

# CMake's checks of the compiler then need no libraries of the target.
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
