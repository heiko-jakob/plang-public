# Builds for Linux on riscv64 with Clang.
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR riscv64)
set(CMAKE_CXX_COMPILER_TARGET riscv64-linux-gnu)

# RV64GC, as Linux distributions use it, and as in lib/CodeGen/CodeGen.cpp.
# Set here and not with CMAKE_CXX_FLAGS_INIT, which would add CXXFLAGS from the
# environment: those are meant for the processor that Plang itself runs on.
set(CMAKE_CXX_FLAGS "-march=rv64gc -mabi=lp64d" CACHE STRING "Flags for every C++ file")

# CMake's checks of the compiler then need no libraries of the target.
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
