// The work behind analyze(): Sema.cpp has the names, declarations and
// statements, Expressions.cpp the expressions.
#pragma once

#include "Basic/Diagnostics.h"
#include "Sema/Program.h"
#include "Syntax/Tree.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include <map>
#include <optional>
#include <set>

namespace plang {

class Analyzer {
public:
  Analyzer(typed::Program &program, Diagnostics &diagnostics)
      : program(program), diagnostics(diagnostics) {}

  void run(const syntax::Procedure &procedure);

  void operator()(const syntax::Assign &assign);
  void operator()(const syntax::Begin &begin);
  void operator()(const syntax::Call &call);
  void operator()(const syntax::Declare &) {} // handled before
  void operator()(const syntax::Display &display);
  void operator()(const syntax::Empty &) {}
  void operator()(const syntax::GoTo &jump);
  void operator()(const syntax::Group &group);
  void operator()(const syntax::If &branch);
  void operator()(const syntax::Procedure &procedure);
  void operator()(const syntax::Return &result);
  void operator()(const syntax::Stop &) { add(typed::Stop()); }
  void operator()(const syntax::Put &put);

private:
  using ExpressionPtr = typed::ExpressionPtr;
  using Operation = typed::Expression::Operation;

  // What a name stands for: a file if all pointers are null.
  struct Meaning {
    typed::Variable *variable = nullptr;
    typed::Procedure *procedure = nullptr;
    typed::Label *label = nullptr;
    // The loops around a label. GO TO cannot lead into a loop from outside,
    // and an inner procedure is only inside the loops that contain its text.
    std::vector<const syntax::Group *> loops;
  };

  // The names of a procedure or a BEGIN block.
  struct Scope {
    Scope *outer;
    typed::Procedure *procedure;
    typed::Block *block;
    std::map<std::string, Meaning> names;
    std::vector<std::string> parameters;
    // Variables with INITIAL or a calculated length.
    struct Setup {
      typed::Variable *variable;
      const syntax::Declare::Attribute *initial;
      const syntax::Expression *length;
    };
    std::vector<Setup> setups;
    // The declarations with ENTRY.
    struct DeclaredEntry {
      const syntax::Declare::Item *item;
      typed::Entry entry;
      bool hasResult;
    };
    std::vector<DeclaredEntry> entries;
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
  void declareProcedure(const syntax::Procedure &procedure);
  void declareParameters(const syntax::Procedure &procedure);
  // Analyzes the statements of a scope, whose names are declared already.
  void enter(Scope &scope, const syntax::Body &statements);
  void setUp(Scope &scope);
  void checkEntries();
  void checkEntryArguments();
  Scope &addScope(const void *source, typed::Procedure *procedure,
                  typed::Block *block);
  Meaning *lookUp(const std::string &name);
  typed::Procedure *procedure() const { return scope->procedure; }
  void declareLabel(const syntax::Name &label);
  void declare(const syntax::Declare &declare);
  void declare(const syntax::Declare::Item &item);
  void declareEntry(const syntax::Declare::Item &item);
  typed::Entry entry(const std::string &name,
                     const syntax::Declare::Attribute *entry,
                     const syntax::Declare::Attribute *returns);
  std::optional<Type> declaredType(const syntax::Declare::Item &item);
  std::optional<Type> declaredCharacter(const syntax::Declare::Item &item);
  bool precision(const syntax::Declare::Attribute &attribute, Type &type);
  void initialize(typed::Variable *variable,
                  const syntax::Declare::Attribute &initial);
  typed::Variable *newVariable(typed::Procedure *owner, const std::string &name,
                               Type type);
  typed::Variable *use(typed::Variable *variable);
  typed::Variable *findVariable(const std::string &name, Loc loc);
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
  ExpressionPtr call(const syntax::Expression &source, const Meaning &callee);
  ExpressionPtr argument(const syntax::Expression &source,
                         const std::optional<Type> &type);
  ExpressionPtr entryArgument(const syntax::Expression &source);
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
  // Converts a value for a variable of the type. A text keeps its length.
  ExpressionPtr toType(ExpressionPtr value, const Type &type);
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
  std::map<const void *, std::unique_ptr<Scope>> scopes; // of a syntax node
  Scope *scope = nullptr;
  // The procedures, and the parameters that stand for one, that are given to a
  // parameter.
  struct EntryArgument {
    const typed::Variable *parameter;
    const typed::Procedure *procedure; // or
    const typed::Variable *variable;
    Loc loc;
  };
  std::vector<EntryArgument> entryArguments;
  // The Entry parameters that are used as functions.
  std::set<const typed::Variable *> usedResults;
  std::map<const syntax::Begin *, std::unique_ptr<typed::Block>> blocks;
  typed::Body *current = nullptr;           // where new statements go
  Loc loc;                                  // of the current statement
  std::vector<const syntax::Group *> loops; // around the current statement
};

} // namespace plang
