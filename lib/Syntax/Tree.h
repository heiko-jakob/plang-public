// The syntax tree: the program as it is written, before names are resolved.
#pragma once

#include "Basic/Source.h"
#include "llvm/Support/raw_ostream.h"
#include <string>
#include <variant>
#include <vector>

namespace plang::syntax {

struct Name {
  Loc loc;
  std::string text; // upper case
};

// A character constant, without its quotes.
struct Constant {
  Loc loc;
  std::string text;
};

// DISPLAY(message);
struct Display {
  Loc loc;
  Constant message;
};

using Statement = std::variant<Display>;

// name: PROCEDURE OPTIONS(MAIN); ... END;
struct Procedure {
  Name name;
  std::vector<Statement> body;
};

void dump(const Procedure &procedure, const Source &source,
          llvm::raw_ostream &out);

} // namespace plang::syntax
