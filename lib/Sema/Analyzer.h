// The work behind analyze(): Sema.cpp has the names, declarations and
// statements, Expressions.cpp the expressions.
#pragma once

#include "Basic/Diagnostics.h"
#include "Sema/Program.h"
#include "Syntax/Tree.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include <map>
#include <optional>

namespace plang {

class Analyzer {
public:
  Analyzer(typed::Program &program, Diagnostics &diagnostics)
      : program(program), diagnostics(diagnostics) {}

  void run(const syntax::Procedure &procedure);

  void operator()(const syntax::Assign &assign);
  void operator()(const syntax::Declare &) {} // handled before
  void operator()(const syntax::Display &display);
  void operator()(const syntax::Empty &) {}
  void operator()(const syntax::GoTo &jump);
  void operator()(const syntax::Group &group);
  void operator()(const syntax::If &branch);
  void operator()(const syntax::Return &) { add(typed::Return()); }
  void operator()(const syntax::Stop &) { add(typed::Stop()); }
  void operator()(const syntax::Put &put);

private:
  using ExpressionPtr = typed::ExpressionPtr;
  using Operation = typed::Expression::Operation;

  // What a name stands for: a variable, a label, or a file if both are null.
  struct Meaning {
    const typed::Variable *variable = nullptr;
    const typed::Label *label = nullptr;
    // The loops around a label. GO TO cannot lead into a loop from outside.
    std::vector<const syntax::Group *> loops;
  };

  // Functions that return a pointer or an optional value return nothing after
  // reporting an error.
  std::nullptr_t error(Loc loc, const llvm::Twine &message) {
    diagnostics.error(loc, message);
    return nullptr;
  }

  template <typename Content> void add(Content content) {
    current->push_back({std::move(content)});
  }
  // Analyzes statements, and returns them instead of adding them.
  typed::Body body(const syntax::Body &statements);
  typed::Body collect(llvm::function_ref<void()> add);

  // Adds the names of all declarations and labels.
  void declareNames(const syntax::Body &statements);
  void declareLabel(const syntax::Name &label);
  void declare(const syntax::Declare &declare);
  void declare(const syntax::Declare::Item &item);
  std::optional<Type> declaredType(const syntax::Declare::Item &item);
  std::optional<Type> declaredCharacter(const syntax::Declare::Item &item);
  bool precision(const syntax::Declare::Attribute &attribute, Type &type);
  void initialize(const typed::Variable *variable,
                  const syntax::Declare::Attribute &initial);
  const typed::Variable *addVariable(const std::string &name, Type type);
  const typed::Variable *findVariable(const std::string &name, Loc loc);
  std::optional<unsigned> findFile(const syntax::Put &put);
  // An assignment without its value.
  std::optional<typed::Assign> target(const syntax::Expression &target);
  std::optional<typed::Assign>
  substringTarget(const syntax::Expression &target);
  void assign(typed::Assign target, ExpressionPtr value);
  // Calculates a value now, and returns a variable that keeps it.
  const typed::Variable *save(const char *name, ExpressionPtr value);
  std::optional<typed::Loop::Specification>
  specification(const typed::Variable *variable,
                const syntax::Group::Specification &source);

  ExpressionPtr expression(const syntax::Expression &source);
  ExpressionPtr number(const syntax::Expression &source);
  ExpressionPtr reference(const syntax::Expression &source);
  ExpressionPtr builtin(const syntax::Expression &source);
  ExpressionPtr stringBuiltin(const syntax::Expression &source);
  ExpressionPtr prefix(const syntax::Expression &source);
  ExpressionPtr infix(const syntax::Expression &source);
  ExpressionPtr power(Loc loc, ExpressionPtr left, ExpressionPtr right);
  // The type and the operands get what the operator needs.
  ExpressionPtr arithmetic(Operation operation, Loc loc, ExpressionPtr left,
                           ExpressionPtr right);
  ExpressionPtr comparison(Operation operation, Loc loc, ExpressionPtr left,
                           ExpressionPtr right);
  ExpressionPtr logical(Operation operation, Loc loc, ExpressionPtr left,
                        ExpressionPtr right);
  ExpressionPtr concatenation(Loc loc, ExpressionPtr left, ExpressionPtr right);
  ExpressionPtr condition(const syntax::Expression &source);
  // Makes a number of the value, or returns nothing if that is not possible.
  ExpressionPtr toNumber(ExpressionPtr value);
  // A whole number, such as a length, as fixed bin(31).
  ExpressionPtr wholeNumber(const syntax::Expression &source);

  static ExpressionPtr make(Operation operation, Type type, Loc loc,
                            ExpressionPtr first = nullptr,
                            ExpressionPtr second = nullptr);
  static ExpressionPtr load(const typed::Variable *variable, Loc loc);
  static ExpressionPtr convert(ExpressionPtr value, Type type);
  static ExpressionPtr toCharacter(ExpressionPtr value);
  static ExpressionPtr toListItem(ExpressionPtr value);
  // Converts to the base and scale of the type, but keeps the precision.
  static ExpressionPtr toBase(ExpressionPtr value, const Type &type);

  typed::Program &program;
  Diagnostics &diagnostics;
  std::map<std::string, Meaning> names;
  typed::Body *current = nullptr;           // where new statements go
  Loc loc;                                  // of the current statement
  std::vector<const syntax::Group *> loops; // around the current statement
};

} // namespace plang
