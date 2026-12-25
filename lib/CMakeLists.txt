add_library(plang-lib STATIC
  Basic/Diagnostics.cpp
  Basic/Source.cpp
  CodeGen/CodeGen.cpp
  CodeGen/Expressions.cpp
  CodeGen/Procedures.cpp
  CodeGen/Statements.cpp
  Driver/Driver.cpp
  Driver/Linker.cpp
  Sema/Expressions.cpp
  Sema/Program.cpp
  Sema/Sema.cpp
  Sema/Type.cpp
  Syntax/Include.cpp
  Syntax/Lexer.cpp
  Syntax/Parser.cpp
  Syntax/Tree.cpp)

target_include_directories(plang-lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(plang-lib SYSTEM PUBLIC ${LLVM_INCLUDE_DIRS})
target_compile_definitions(plang-lib PUBLIC ${LLVM_DEFINITIONS_LIST})
target_compile_options(plang-lib PUBLIC -Wall -Wextra)
if(NOT LLVM_ENABLE_RTTI)
  target_compile_options(plang-lib PUBLIC -fno-rtti)
endif()

if(LLVM_LINK_LLVM_DYLIB)
  target_link_libraries(plang-lib PUBLIC LLVM)
else()
  llvm_map_components_to_libnames(llvm_libraries
    Core Support Target TargetParser AArch64 PowerPC RISCV SystemZ X86)
  target_link_libraries(plang-lib PUBLIC ${llvm_libraries})
endif()
