// The typed tree: the program with all names resolved, and every default,
// conversion and check of PL/I written out. Code generation needs nothing else.
#pragma once

#include "Basic/Source.h"
#include "Sema/Type.h"
#include "llvm/Support/raw_ostream.h"
#include <memory>
#include <string>
#include <variant>
#include <vector>

namespace plang::typed {

struct Variable {
  std::string name;
  Type type;
};

struct Expression;
using ExpressionPtr = std::unique_ptr<Expression>;

struct Expression {
  enum Operation {
    Constant, // integer, real or text holds the value
    Load,     // the value of a variable
    Convert,  // to the type of the expression
    Negate,
    Add,
    Subtract,
    Multiply,
    Divide,
    // Fixed ** constant, Float ** Fixed bin(31), Float ** Float.
    PowerFixed,
    PowerInteger,
    Power,
    Absolute,
    Sign,
    Mod,
    Minimum,
    Maximum,
    // The results are Bit(1). The operands of a comparison have the same base.
    Equal,
    NotEqual,
    Less,
    LessEqual,
    Greater,
    GreaterEqual,
    And,
    Or,
    Not,
    // Character values. Fixed bin(31) operands give places and lengths.
    Concatenate, // two operands or more
    Substring,   // text, start and, if it is given, length
    Length,
    Index,
  };
  Operation operation;
  Type type;
  Loc loc;
  std::vector<ExpressionPtr> operands;
  int64_t integer = 0; // Fixed or Bit constant, without its point
  double real = 0;     // Float constant
  std::string text;    // Character constant
  const Variable *variable = nullptr;
};

struct Statement;
using Body = std::vector<Statement>;

// The place of a label, and the target of GoTo.
struct Label {
  std::string name;
};

struct Assign {
  const Variable *target;
  // Has the type of the target. Only the length of a Character value can
  // differ.
  ExpressionPtr value = nullptr;
  // SUBSTR(target, start, length) = value. Both are null for a whole variable,
  // and the length can be missing.
  ExpressionPtr start = nullptr, length = nullptr;
};

// Writes a character value to CONSOLE.
struct Display {
  ExpressionPtr message;
};

// A file the program uses. All are print files so far.
struct File {
  std::string name;
  std::string ddname; // the name on MVS, and in the variable DD_NAME
};

// Ends the current line of a file and leaves lines - 1 empty ones.
struct PutSkip {
  unsigned file; // index in Program::files
  ExpressionPtr lines;
};

// Writes a character value to a file, at the next tab position.
struct PutList {
  unsigned file;
  ExpressionPtr value;
};

struct GoTo {
  const Label *label;
};

struct If {
  ExpressionPtr condition;
  Body thenBody, elseBody;
};

// The specifications of a DO statement, one after the other. For each, "start"
// sets the variable, then the body runs as long as the condition holds, with
// "next" after each round. Without "next", the body runs at most once.
struct Loop {
  struct Specification {
    Body start;
    ExpressionPtr condition; // none: always true
    bool repeats;
    Body next;
  };
  std::vector<Specification> specifications;
  Body body;
};

struct Return {};
struct Stop {};

struct Statement {
  std::variant<Assign, Display, GoTo, If, const Label *, Loop, PutList, PutSkip,
               Return, Stop>
      content;
};

struct Program {
  std::string name;
  std::vector<File> files;
  std::vector<std::unique_ptr<Variable>> variables;
  std::vector<std::unique_ptr<Label>> labels;
  Body body;
};

void dump(const Program &program, llvm::raw_ostream &out);

} // namespace plang::typed
