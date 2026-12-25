#include "Sema/Sema.h"

#include "Sema/Analyzer.h"
#include "llvm/ADT/STLExtras.h"

using namespace plang;
using llvm::StringRef;

void Analyzer::run(const syntax::Procedure &procedure) {
  program.name = procedure.name.text;
  // Declarations are collected before anything else, because PL/I allows a
  // declaration after the first use of its name.
  for (const syntax::Statement &statement : procedure.body)
    if (const auto *declaration = std::get_if<syntax::Declare>(&statement))
      declare(*declaration);
  for (const syntax::Statement &statement : procedure.body)
    std::visit(*this, statement);
}

void Analyzer::declare(const syntax::Declare &declare) {
  for (const syntax::Declare::Item &item : declare.items)
    this->declare(item);
}

static bool isFileAttribute(StringRef name) {
  return name == "FILE" || name == "STREAM" || name == "OUTPUT" ||
         name == "PRINT";
}

static const syntax::Declare::Attribute *
find(const syntax::Declare::Item &item, StringRef name) {
  for (const syntax::Declare::Attribute &attribute : item.attributes)
    if (attribute.name.text == name)
      return &attribute;
  return nullptr;
}

void Analyzer::declare(const syntax::Declare::Item &item) {
  const std::string &name = item.name.text;
  if (names.count(name)) {
    error(item.name.loc, name + " is declared twice");
    return;
  }

  const syntax::Declare::Attribute *forFile = nullptr, *forVariable = nullptr;
  for (const syntax::Declare::Attribute &attribute : item.attributes)
    (isFileAttribute(attribute.name.text) ? forFile : forVariable) = &attribute;
  if (forFile && forVariable)
    error(item.name.loc, "the attributes " + forFile->name.text + " and " +
                             forVariable->name.text + " contradict each other");
  if (forFile) {
    names[name] = {};
    if (name != "SYSPRINT" && !find(item, "PRINT")) // SYSPRINT always has it
      error(item.name.loc,
            "files without the attribute PRINT are not supported yet");
    return;
  }

  std::optional<Type> type = declaredType(item);
  // After an error, a type is assumed so that the name is known.
  const typed::Variable *variable =
      addVariable(name, type.value_or(Type::floating(false, 6)));
  if (const auto *initial = find(item, "INITIAL"); initial && type)
    initialize(variable, *initial);
}

// The first letter of a name decides, unless base or scale are declared.
static Type defaultType(StringRef name) {
  return name[0] >= 'I' && name[0] <= 'N' ? Type::fixed(true, 15)
                                          : Type::floating(false, 6);
}

std::optional<Type> Analyzer::declaredType(const syntax::Declare::Item &item) {
  const syntax::Declare::Attribute *digits = nullptr;
  bool arithmetic = false, valid = true;
  for (const syntax::Declare::Attribute &attribute : item.attributes) {
    StringRef name = attribute.name.text;
    bool here = name == "FIXED" || name == "FLOAT" || name == "BINARY" ||
                name == "DECIMAL" || name == "REAL";
    arithmetic |= here;
    if (name == "INITIAL" || attribute.arguments.empty())
      continue;
    if (!here || digits) {
      error(attribute.name.loc, digits ? "the precision is given twice"
                                       : name + " cannot have a value");
      valid = false;
    }
    digits = &attribute;
  }
  for (auto [first, second] : {std::pair("FIXED", "FLOAT"),
                               std::pair("BINARY", "DECIMAL")})
    if (find(item, first) && find(item, second)) {
      error(item.name.loc, llvm::Twine("the attributes ") + first + " and " +
                               second + " contradict each other");
      valid = false;
    }
  if (!valid)
    return std::nullopt;
  if (!arithmetic)
    return defaultType(item.name.text);

  bool binary = find(item, "BINARY");
  Type type = Type::floating(binary, binary ? 21 : 6);
  if (find(item, "FIXED"))
    type = Type::fixed(binary, binary ? 15 : 5);
  if (digits && !precision(*digits, type))
    return std::nullopt;
  if (type.kind == Type::Fixed && !binary) {
    error(item.name.loc,
          find(item, "DECIMAL")
              ? "FIXED DECIMAL variables are not supported yet"
              : "FIXED without BINARY means FIXED DECIMAL, which is not "
                "supported yet");
    return std::nullopt;
  }
  return type;
}

// A whole number with an optional sign, as in (15,-2).
static std::optional<int> wholeNumber(const syntax::Expression &value) {
  if (value.kind == syntax::Expression::Prefix && value.text != "^") {
    std::optional<int> number = wholeNumber(value.operands[0]);
    if (number && value.text == "-")
      *number = -*number;
    return number;
  }
  int number;
  if (value.kind != syntax::Expression::Number ||
      StringRef(value.text).getAsInteger(10, number))
    return std::nullopt;
  return number;
}

bool Analyzer::precision(const syntax::Declare::Attribute &attribute,
                         Type &type) {
  std::vector<int> numbers;
  for (const syntax::Expression &argument : attribute.arguments) {
    std::optional<int> number = wholeNumber(argument);
    if (!number) {
      error(argument.loc, "expected a whole number");
      return false;
    }
    numbers.push_back(*number);
  }
  if (numbers.size() > (type.kind == Type::Fixed ? 2 : 1)) {
    error(attribute.arguments.back().loc,
          type.kind == Type::Fixed ? "the precision has at most two numbers"
                                   : "FLOAT has no scale factor");
    return false;
  }
  int most = maxPrecision(type.kind, type.binary);
  if (numbers[0] < 1 || numbers[0] > most) {
    error(attribute.arguments[0].loc,
          "the precision has to be from 1 to " + llvm::Twine(most));
    return false;
  }
  type.precision = numbers[0];
  if (numbers.size() == 2) {
    if (numbers[1] < -128 || numbers[1] > 127) {
      error(attribute.arguments[1].loc,
            "the scale factor has to be from -128 to 127");
      return false;
    }
    type.scale = numbers[1];
  }
  return true;
}

void Analyzer::initialize(const typed::Variable *variable,
                          const syntax::Declare::Attribute &initial) {
  if (initial.arguments.size() != 1) {
    error(initial.name.loc, "INITIAL needs exactly one value here");
    return;
  }
  const syntax::Expression *value = &initial.arguments[0];
  if (value->kind == syntax::Expression::Prefix && value->text != "^")
    value = &value->operands[0];
  if (value->kind != syntax::Expression::Number &&
      value->kind != syntax::Expression::String) {
    error(value->loc, "INITIAL needs a constant");
    return;
  }
  assign(variable, expression(initial.arguments[0]));
}

const typed::Variable *Analyzer::addVariable(const std::string &name,
                                             Type type) {
  program.variables.push_back(
      std::make_unique<typed::Variable>(typed::Variable{name, type}));
  names[name] = {program.variables.back().get()};
  return program.variables.back().get();
}

// A variable that is not declared is legal and gets its default attributes.
const typed::Variable *Analyzer::findVariable(const std::string &name,
                                              Loc loc) {
  auto found = names.find(name);
  if (found == names.end()) {
    Type type = defaultType(name);
    diagnostics.warning(loc, name + " is not declared, so it is " +
                                 (type.kind == Type::Fixed
                                      ? "FIXED BINARY(15)"
                                      : "FLOAT DECIMAL(6)"));
    return addVariable(name, type);
  }
  if (!found->second.variable)
    return error(loc, name + " is a file, not a variable");
  return found->second.variable;
}

void Analyzer::assign(const typed::Variable *target, ExpressionPtr value) {
  if (!value || !target)
    return;
  if (!value->type.isArithmetic()) {
    error(value->loc, "text cannot be converted to a number yet");
    return;
  }
  program.body.push_back(
      typed::Assign{target, convert(std::move(value), target->type)});
}

void Analyzer::operator()(const syntax::Assign &assign) {
  ExpressionPtr value = expression(assign.value);
  std::vector<const typed::Variable *> targets;
  for (const syntax::Expression &target : assign.targets) {
    if (!target.operands.empty())
      error(target.loc, target.text + " is not an array");
    else if (const auto *variable = findVariable(target.text, target.loc))
      targets.push_back(variable);
  }
  if (!value || targets.empty())
    return;
  // The value is calculated once, and each variable gets its own conversion.
  if (targets.size() > 1 && value->type.isArithmetic()) {
    program.variables.push_back(std::make_unique<typed::Variable>(
        typed::Variable{"(value)", value->type}));
    const typed::Variable *saved = program.variables.back().get();
    Loc loc = value->loc;
    this->assign(saved, std::move(value));
    for (const typed::Variable *target : targets)
      this->assign(target, load(saved, loc));
    return;
  }
  this->assign(targets[0], std::move(value));
}

void Analyzer::operator()(const syntax::Display &display) {
  ExpressionPtr message = expression(display.message);
  if (!message)
    return;
  message = toCharacter(std::move(message));
  // The limit of PL/I (F), manual C28-8201. The runtime applies it.
  if (message->type.length > 126)
    diagnostics.warning(message->loc,
                        "DISPLAY shows only the first 126 characters");
  program.body.push_back(typed::Display{std::move(message)});
}

void Analyzer::operator()(const syntax::Put &put) {
  std::optional<unsigned> file = findFile(put);
  // SKIP takes effect before the list, wherever it is written.
  if (put.skip) {
    ExpressionPtr lines;
    if (put.lines) {
      lines = expression(*put.lines);
      if (lines && !requireArithmetic(*lines))
        lines = nullptr;
    } else {
      lines = make(Operation::Constant, Type::fixed(false, 1), put.loc);
      lines->integer = 1;
    }
    if (lines) {
      lines = convert(std::move(lines), Type::fixed(true, 31));
      if (lines->operation == Operation::Constant && lines->integer <= 0)
        error(lines->loc, "SKIP(0), printing over the same line, is not "
                          "supported yet");
      else if (lines->operation == Operation::Constant &&
               lines->integer > 32767)
        error(lines->loc, "SKIP can move at most 32767 lines");
      else if (file)
        program.body.push_back(typed::PutSkip{*file, std::move(lines)});
    }
  }
  for (const syntax::Expression &item : put.items) {
    ExpressionPtr value = expression(item);
    if (value && file)
      program.body.push_back(typed::PutList{*file, toCharacter(std::move(value))});
  }
}

// Returns the index in Program::files. A file is added at its first use, so
// files that are only declared are never created.
std::optional<unsigned> Analyzer::findFile(const syntax::Put &put) {
  // Without FILE, PUT writes to SYSPRINT, which needs no declaration.
  std::string name = put.file ? put.file->text : "SYSPRINT";
  auto found = names.find(name);
  if (found != names.end() && found->second.variable) {
    error(put.file ? put.file->loc : put.loc, name + " is not a file");
    return std::nullopt;
  }
  if (name != "SYSPRINT" && found == names.end()) {
    error(put.file->loc, "the file " + name + " is not declared; add DECLARE " +
                             name + " FILE STREAM OUTPUT PRINT;");
    return std::nullopt;
  }
  // MVS knows a file by the first 8 characters of its name (manual C28-8201,
  // "Associating Data Sets with Files").
  std::string ddname = name.substr(0, 8);
  for (unsigned i = 0; i < program.files.size(); ++i) {
    if (program.files[i].name == name)
      return i;
    if (program.files[i].ddname == ddname)
      diagnostics.warning(put.file->loc,
                          "the files " + program.files[i].name + " and " + name +
                              " are both known as " + ddname +
                              ", so they overwrite each other");
  }
  program.files.push_back({name, ddname});
  return program.files.size() - 1;
}

typed::Program plang::analyze(const syntax::Procedure &procedure,
                              Diagnostics &diagnostics) {
  typed::Program program;
  Analyzer(program, diagnostics).run(procedure);
  return program;
}
