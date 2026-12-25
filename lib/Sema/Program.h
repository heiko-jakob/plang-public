// The typed tree: the program with all names resolved, and every default,
// conversion and check of PL/I written out. Code generation needs nothing else.
#pragma once

#include "llvm/Support/raw_ostream.h"
#include <string>
#include <variant>
#include <vector>

namespace plang::typed {

// Writes a character value to CONSOLE.
struct Display {
  std::string text;
};

using Action = std::variant<Display>;

struct Program {
  std::string name;
  std::vector<Action> actions;
};

void dump(const Program &program, llvm::raw_ostream &out);

} // namespace plang::typed
