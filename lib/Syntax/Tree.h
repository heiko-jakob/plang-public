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

struct Expression {
  enum Kind {
    String,    // text is the value
    Number,    // text is the constant as written
    Reference, // text is the name, operands are the arguments
    Prefix,    // text is the operator: + - ^
    Infix,     // text is the operator
  };
  Kind kind;
  Loc loc; // for an infix operation, the place of its operator
  std::string text;
  std::vector<Expression> operands;
};

// target, target, ... = value;
struct Assign {
  Loc loc;
  std::vector<Expression> targets;
  Expression value;
};

// DISPLAY(message);
struct Display {
  Loc loc;
  Expression message;
};

// PUT FILE(file) SKIP(lines) LIST(items); where each part is optional.
struct Put {
  Loc loc;
  std::optional<Name> file;
  bool skip = false;
  std::optional<Expression> lines; // SKIP alone means SKIP(1)
  std::vector<Expression> items;
};

// DECLARE name attributes, name attributes, ...;
struct Declare {
  struct Attribute {
    Name name; // the full keyword, so CHARACTER for CHAR
    std::vector<Expression> arguments;
  };
  struct Item {
    Name name;
    std::vector<Attribute> attributes; // in the order written
  };
  Loc loc;
  std::vector<Item> items; // names in parentheses are listed one by one
};

using Statement = std::variant<Assign, Declare, Display, Put>;

// name: PROCEDURE OPTIONS(MAIN); ... END;
struct Procedure {
  Name name;
  std::vector<Statement> body;
};

void dump(const Procedure &procedure, const Source &source,
          llvm::raw_ostream &out);

} // namespace plang::syntax
