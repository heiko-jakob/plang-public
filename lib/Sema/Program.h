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
  };
  Operation operation;
  Type type;
  Loc loc;
  std::vector<ExpressionPtr> operands;
  int64_t integer = 0; // Fixed constant, without its point
  double real = 0;     // Float constant
  std::string text;    // Character constant
  const Variable *variable = nullptr;
};

struct Assign {
  const Variable *target;
  ExpressionPtr value; // has the type of the target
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

using Statement = std::variant<Assign, Display, PutSkip, PutList>;

struct Program {
  std::string name;
  std::vector<File> files;
  std::vector<std::unique_ptr<Variable>> variables;
  std::vector<Statement> body;
};

void dump(const Program &program, llvm::raw_ostream &out);

} // namespace plang::typed
