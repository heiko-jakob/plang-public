// The typed tree: the program with all names resolved, and every default,
// conversion and check of PL/I written out. Code generation needs nothing else.
#pragma once

#include "Basic/Source.h"
#include "Sema/Type.h"
#include "llvm/Support/raw_ostream.h"
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace plang::typed {

struct Procedure;

// What a call of a procedure has to know.
struct Entry {
  // False for a parameter declared as ENTRY alone: arguments are then passed as
  // they are.
  bool hasParameters = true;
  std::vector<std::optional<Type>> parameters; // without a type: as they are
  // False for a parameter declared without RETURNS.
  bool hasResult = true;
  Type result;
};

struct Variable {
  enum Storage {
    Automatic,
    Static,
    Dynamic,   // gets its place from Allocate
    Parameter, // stands for the argument
  };
  std::string name;
  Type type;
  Storage storage = Automatic;
  const Procedure *owner = nullptr;
  // Holds the length of an adjustable text.
  Variable *length = nullptr;
  Entry entry; // of an Entry parameter
  // An inner procedure uses the variable too.
  bool captured = false;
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
    // Calls "procedure", or the Entry parameter "variable". Each operand is one
    // of the three operations below.
    Call,
    Reference,  // the argument is the variable itself
    Copy,       // the argument is a new variable with the value of the operand
    EntryValue, // "procedure", or the Entry parameter "variable"
  };
  Operation operation;
  Type type;
  Loc loc;
  std::vector<ExpressionPtr> operands;
  int64_t integer = 0; // Fixed or Bit constant, without its point
  double real = 0;     // Float constant
  std::string text;    // Character constant
  const Variable *variable = nullptr;
  const Procedure *procedure = nullptr;
};

struct Statement;
using Body = std::vector<Statement>;

struct Block;

// The place of a label, and the target of GoTo.
struct Label {
  std::string name;
  const Procedure *owner;
  Block *block;
  // A GoTo comes from a block or a procedure inside.
  bool fromBlock = false, fromProcedure = false;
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

// Makes the place for a Dynamic variable, after its length is calculated. The
// place exists until the block ends.
struct Allocate {
  const Variable *variable;
};

struct CallStatement {
  ExpressionPtr call;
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

struct Return {
  ExpressionPtr value; // has the type of the result, or is null
};
struct Stop {};

struct Begin {
  std::unique_ptr<Block> block;
};

struct Statement {
  std::variant<Allocate, Assign, Begin, CallStatement, Display, GoTo, If,
               const Label *, Loop, PutList, PutSkip, Return, Stop>
      content;
};

// The statements of a procedure or a BEGIN block.
struct Block {
  Body setup; // the lengths and first values of variables
  Body body;
  // GoTo leads from an inner block or procedure to a label in this block.
  bool isTarget = false;
};

struct Procedure {
  std::string name;
  Procedure *outer; // null for the main procedure
  Entry entry;
  std::vector<Variable *> parameters;
  // Those of its blocks are here too.
  std::vector<std::unique_ptr<Variable>> variables;
  std::vector<std::unique_ptr<Label>> labels;
  std::unique_ptr<Block> block = std::make_unique<Block>();
};

struct Program {
  std::string name;
  std::vector<File> files;
  std::vector<std::unique_ptr<Procedure>> procedures; // the first one is main
  Body setup; // the first values of static variables
};

void dump(const Program &program, llvm::raw_ostream &out);

} // namespace plang::typed
