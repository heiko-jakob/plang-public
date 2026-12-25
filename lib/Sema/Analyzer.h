// The work behind analyze(): Sema.cpp has the names, declarations and
// statements, Expressions.cpp the expressions.
#pragma once

#include "Basic/Diagnostics.h"
#include "Sema/Program.h"
#include "Syntax/Tree.h"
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
  void operator()(const syntax::Put &put);

private:
  using ExpressionPtr = typed::ExpressionPtr;
  using Operation = typed::Expression::Operation;

  // What a name stands for: a file, or a variable.
  struct Meaning {
    const typed::Variable *variable = nullptr;
  };

  // Functions that return a pointer or an optional value return nothing after
  // reporting an error.
  std::nullptr_t error(Loc loc, const llvm::Twine &message) {
    diagnostics.error(loc, message);
    return nullptr;
  }

  void declare(const syntax::Declare &declare);
  void declare(const syntax::Declare::Item &item);
  std::optional<Type> declaredType(const syntax::Declare::Item &item);
  bool precision(const syntax::Declare::Attribute &attribute, Type &type);
  void initialize(const typed::Variable *variable,
                  const syntax::Declare::Attribute &initial);
  const typed::Variable *addVariable(const std::string &name, Type type);
  const typed::Variable *findVariable(const std::string &name, Loc loc);
  std::optional<unsigned> findFile(const syntax::Put &put);
  void assign(const typed::Variable *target, ExpressionPtr value);

  ExpressionPtr expression(const syntax::Expression &source);
  ExpressionPtr number(const syntax::Expression &source);
  ExpressionPtr reference(const syntax::Expression &source);
  ExpressionPtr builtin(const syntax::Expression &source);
  ExpressionPtr prefix(const syntax::Expression &source);
  ExpressionPtr infix(const syntax::Expression &source);
  ExpressionPtr power(const syntax::Expression &source, ExpressionPtr left,
                      ExpressionPtr right);
  bool requireArithmetic(const typed::Expression &value);

  static ExpressionPtr make(Operation operation, Type type, Loc loc,
                            ExpressionPtr first = nullptr,
                            ExpressionPtr second = nullptr);
  static ExpressionPtr load(const typed::Variable *variable, Loc loc);
  static ExpressionPtr convert(ExpressionPtr value, Type type);
  static ExpressionPtr toCharacter(ExpressionPtr value);
  // Converts to the base and scale of the type, but keeps the precision.
  static ExpressionPtr toBase(ExpressionPtr value, const Type &type);

  typed::Program &program;
  Diagnostics &diagnostics;
  std::map<std::string, Meaning> names;
};

} // namespace plang
