// The syntax tree: the program as it is written, before names are resolved.
#pragma once

#include "Basic/Source.h"
#include "llvm/Support/raw_ostream.h"
#include <optional>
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

// PUT FILE(file) SKIP(lines) LIST(items); where each part is optional.
struct Put {
  Loc loc;
  std::optional<Name> file;
  std::optional<unsigned> skip; // SKIP alone means SKIP(1)
  std::vector<Constant> items;
};

// DECLARE name attributes, name attributes, ...;
struct Declare {
  struct Item {
    Name name;
    std::vector<Name> attributes; // checked by the parser, in any order
  };
  Loc loc;
  std::vector<Item> items;
};

using Statement = std::variant<Declare, Display, Put>;

// name: PROCEDURE OPTIONS(MAIN); ... END;
struct Procedure {
  Name name;
  std::vector<Statement> body;
};

void dump(const Procedure &procedure, const Source &source,
          llvm::raw_ostream &out);

} // namespace plang::syntax
