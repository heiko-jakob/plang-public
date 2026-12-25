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
    Bits,      // a bit constant such as '1'B, text is the value
    Number,    // text is the constant as written
    Reference, // text is the name, operands are the arguments
    Prefix,    // text is the operator: + - ^
    Infix,     // text is the operator
    Asterisk,  // the length in CHARACTER(*)
  };
  Kind kind;
  Loc loc; // for an infix operation, the place of its operator
  std::string text;
  std::vector<Expression> operands;
  bool inParentheses = false; // an argument (A) is passed as a copy of A
};

// target, target, ... = value;
struct Assign {
  std::vector<Expression> targets;
  Expression value;
};

// DISPLAY(message);
struct Display {
  Expression message;
};

// PUT FILE(file) SKIP(lines) LIST(items); where each part is optional.
struct Put {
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
    // Of ENTRY the attributes of each parameter, of RETURNS those of the
    // result.
    std::vector<std::vector<Attribute>> types;
    bool hasTypes = false; // ENTRY alone says nothing about the parameters
  };
  struct Item {
    Name name;
    std::vector<Attribute> attributes; // in the order written
  };
  std::vector<Item> items; // names in parentheses are listed one by one
};

struct Statement;
using Body = std::vector<Statement>;

// IF condition THEN statement ELSE statement
struct If {
  Expression condition;
  Body thenBody, elseBody; // at most one statement each
};

// DO; ... END; in all its forms.
struct Group {
  // from TO to BY by WHILE(condition)
  struct Specification {
    Expression from;
    std::optional<Expression> to, by, condition;
  };
  std::optional<Expression> condition; // DO WHILE(condition);
  std::optional<Expression> variable;  // DO variable = specification, ...;
  std::vector<Specification> specifications;
  Body body;
};

// GO TO label;
struct GoTo {
  Name label;
};

// CALL procedure(arguments);
struct Call {
  Expression procedure; // a reference
};

struct Return {
  std::optional<Expression> value;
};
struct Stop {};
struct Empty {}; // a semicolon alone

// BEGIN; ... END;
struct Begin {
  Body body;
};

// name: PROCEDURE(parameters) RETURNS(attributes); ... END;
struct Procedure {
  Name name;
  std::vector<Name> parameters;
  std::optional<Declare::Attribute> returns;
  Body body;
};

struct Statement {
  Loc loc;
  std::vector<Name> labels;
  std::variant<Empty, Assign, Begin, Call, Declare, Display, GoTo, Group, If,
               Procedure, Put, Return, Stop>
      content;
};

void dump(const Procedure &procedure, const Source &source,
          llvm::raw_ostream &out);

} // namespace plang::syntax
