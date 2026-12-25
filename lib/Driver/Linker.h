// Turns an object file into a program.
#pragma once

#include "Driver/Driver.h"
#include "llvm/Support/Error.h"

namespace plang {

// Calls the linker program of the options, a C compiler such as clang or gcc.
// It knows where the system keeps its start files and C library.
llvm::Error link(const Options &options, const llvm::Triple &triple,
                 llvm::StringRef object, llvm::StringRef output);

} // namespace plang
