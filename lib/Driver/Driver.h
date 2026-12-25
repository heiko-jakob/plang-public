// Runs the stages of the compiler in order.
#pragma once

#include "llvm/TargetParser/Triple.h"
#include <string>
#include <vector>

namespace plang {

enum class Output { Program, Object, LLVM, Syntax, Typed };

struct Options {
  std::string input;
  std::string output; // empty: derived from the input
  Output kind = Output::Program;
  std::string target; // empty: this machine
  std::string linker = "clang";
  std::vector<std::string> includeFolders;
  std::string runtimeDirectory; // holds PROCESSOR-linux-gnu/libplang.a
};

// Returns the exit code. Messages go to standard error.
int compile(const Options &options);

} // namespace plang
