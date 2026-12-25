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

// A file the program uses. All are print files so far.
struct File {
  std::string name;
  std::string ddname; // the name on MVS, and in the variable DD_NAME
};

// Ends the current line of a file and leaves lines - 1 empty ones.
struct PutSkip {
  unsigned file; // index in Program::files
  unsigned lines;
};

// Writes a character value to a file, at the next tab position.
struct PutListCharacter {
  unsigned file;
  std::string text;
};

using Action = std::variant<Display, PutSkip, PutListCharacter>;

struct Program {
  std::string name;
  std::vector<File> files;
  std::vector<Action> actions;
};

void dump(const Program &program, llvm::raw_ostream &out);

} // namespace plang::typed
