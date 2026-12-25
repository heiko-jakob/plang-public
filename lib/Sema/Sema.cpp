#include "Sema/Sema.h"

#include "Sema/Analyzer.h"
#include "llvm/ADT/STLExtras.h"
#include <functional>
#include <iterator>
#include <utility>

using namespace plang;
using llvm::StringRef;

// The first letter of a name decides, unless base or scale are declared.
static Type defaultType(StringRef name) {
  return name[0] >= 'I' && name[0] <= 'N' ? Type::fixed(true, 15)
                                          : Type::floating(false, 6);
}

void Analyzer::run(const syntax::Procedure &procedure) {
  program.name = procedure.name.text;
  program.procedures.push_back(std::make_unique<typed::Procedure>(
      typed::Procedure{program.name, nullptr, {}, {}, {}, {}}));
  typed::Procedure *main = program.procedures.back().get();
  scope = &addScope(&procedure, main, main->block.get());
  declareNames(procedure.body);
  enter(*scope, procedure.body);
  checkEntryArguments();
}

Analyzer::Scope &Analyzer::addScope(const void *source,
                                    typed::Procedure *procedure,
                                    typed::Block *block) {
  auto &result = scopes[source];
  result =
      std::make_unique<Scope>(Scope{scope, procedure, block, {}, {}, {}, {}});
  return *result;
}

Analyzer::Meaning *Analyzer::lookUp(const std::string &name) {
  for (Scope *place = scope; place; place = place->outer)
    if (auto found = place->names.find(name); found != place->names.end())
      return &found->second;
  return nullptr;
}

void Analyzer::enter(Scope &inner, const syntax::Body &statements) {
  Scope *outer = std::exchange(scope, &inner);
  checkEntries();
  inner.block->setup = collect([&] { setUp(inner); });
  inner.block->body = body(statements);
  scope = outer;
}

// Variables with a calculated length come last, because their lengths can
// depend on the first values of the others.
void Analyzer::setUp(Scope &scope) {
  for (const Scope::Setup &setup : scope.setups) {
    if (setup.length)
      continue;
    if (setup.variable->storage != typed::Variable::Static) {
      initialize(setup.variable, *setup.initial);
      continue;
    }
    typed::Body first =
        collect([&] { initialize(setup.variable, *setup.initial); });
    std::move(first.begin(), first.end(), std::back_inserter(program.setup));
  }
  for (const Scope::Setup &setup : scope.setups) {
    if (!setup.length)
      continue;
    ExpressionPtr length = wholeNumber(*setup.length);
    if (!length)
      continue;
    Type type = length->type;
    auto limit = [&](Operation operation, int64_t value) {
      ExpressionPtr constant =
          make(Operation::Constant, type, setup.length->loc);
      constant->integer = value;
      length = make(operation, type, setup.length->loc, std::move(length),
                    std::move(constant));
    };
    limit(Operation::Maximum, 0);
    limit(Operation::Minimum, Type::maxLength);
    add(typed::Assign{setup.variable->length, std::move(length)});
    add(typed::Allocate{setup.variable});
    if (setup.initial)
      initialize(setup.variable, *setup.initial);
  }
}

typed::Body Analyzer::collect(llvm::function_ref<void()> add) {
  typed::Body result;
  typed::Body *outer = std::exchange(current, &result);
  add();
  current = outer;
  return result;
}

typed::Body Analyzer::body(const syntax::Body &statements) {
  return collect([&] {
    for (const syntax::Statement &statement : statements) {
      for (const syntax::Name &label : statement.labels)
        if (const typed::Label *known = scope->names[label.text].label)
          add(known);
      loc = statement.loc;
      std::visit(*this, statement.content);
    }
  });
}

// Names are collected before anything else, because PL/I allows a declaration
// after the first use of its name.
void Analyzer::declareNames(const syntax::Body &statements) {
  for (const syntax::Statement &statement : statements) {
    for (const syntax::Name &label : statement.labels)
      declareLabel(label);
    const auto &content = statement.content;
    if (const auto *some = std::get_if<syntax::Declare>(&content)) {
      declare(*some);
    } else if (const auto *branch = std::get_if<syntax::If>(&content)) {
      declareNames(branch->thenBody);
      declareNames(branch->elseBody);
    } else if (const auto *group = std::get_if<syntax::Group>(&content)) {
      bool loop = group->condition || group->variable;
      if (loop)
        loops.push_back(group);
      declareNames(group->body);
      if (loop)
        loops.pop_back();
    } else if (const auto *begin = std::get_if<syntax::Begin>(&content)) {
      auto block = std::make_unique<typed::Block>();
      Scope &inner = addScope(begin, procedure(), block.get());
      blocks[begin] = std::move(block);
      Scope *outer = std::exchange(scope, &inner);
      declareNames(begin->body);
      scope = outer;
    } else if (const auto *some = std::get_if<syntax::Procedure>(&content)) {
      declareProcedure(*some);
    }
  }
}

void Analyzer::declareProcedure(const syntax::Procedure &source) {
  const std::string &name = source.name.text;
  Meaning &meaning = scope->names[name];
  // DECLARE name ENTRY can come before the procedure.
  bool isDeclared = meaning.variable || meaning.label || meaning.procedure;
  if (isDeclared)
    error(source.name.loc, name + " is declared twice");
  program.procedures.push_back(std::make_unique<typed::Procedure>(
      typed::Procedure{name, procedure(), {}, {}, {}, {}}));
  typed::Procedure *result = program.procedures.back().get();
  if (!isDeclared)
    meaning.procedure = result;

  Scope &inner = addScope(&source, result, result->block.get());
  Scope *outer = std::exchange(scope, &inner);
  for (const syntax::Name &parameter : source.parameters)
    inner.parameters.push_back(parameter.text);
  declareNames(source.body);
  declareParameters(source);
  scope = outer;
}

void Analyzer::declareParameters(const syntax::Procedure &source) {
  typed::Procedure *result = procedure();
  result->entry =
      entry(result->name, nullptr, source.returns ? &*source.returns : nullptr);
  for (const syntax::Name &name : source.parameters) {
    Meaning &meaning = scope->names[name.text];
    if (!meaning.variable) {
      if (meaning.label || meaning.procedure)
        error(name.loc, name.text + " is declared twice");
      meaning.variable = newVariable(result, name.text, defaultType(name.text));
      meaning.variable->storage = typed::Variable::Parameter;
    }
    if (llvm::is_contained(result->parameters, meaning.variable))
      error(name.loc, "the parameter " + name.text + " is given twice");
    result->parameters.push_back(meaning.variable);
    result->entry.parameters.push_back(meaning.variable->type);
  }
}

void Analyzer::operator()(const syntax::Procedure &source) {
  enter(*scopes[&source], source.body);
}

void Analyzer::operator()(const syntax::Begin &source) {
  enter(*scopes[&source], source.body);
  add(typed::Begin{std::move(blocks[&source])});
}

void Analyzer::declareLabel(const syntax::Name &label) {
  if (scope->names.count(label.text)) {
    error(label.loc, label.text + " is declared twice");
    return;
  }
  auto &labels = procedure()->labels;
  labels.push_back(std::make_unique<typed::Label>(
      typed::Label{label.text, procedure(), scope->block}));
  scope->names[label.text] = {nullptr, nullptr, labels.back().get(), loops};
}

void Analyzer::declare(const syntax::Declare &declare) {
  for (const syntax::Declare::Item &item : declare.items)
    this->declare(item);
}

static bool isFileAttribute(StringRef name) {
  return name == "FILE" || name == "STREAM" || name == "OUTPUT" ||
         name == "PRINT";
}

static const syntax::Declare::Attribute *find(const syntax::Declare::Item &item,
                                              StringRef name) {
  for (const syntax::Declare::Attribute &attribute : item.attributes)
    if (attribute.name.text == name)
      return &attribute;
  return nullptr;
}

void Analyzer::declare(const syntax::Declare::Item &item) {
  const std::string &name = item.name.text;
  if (find(item, "ENTRY") || find(item, "RETURNS")) {
    declareEntry(item);
    return;
  }
  if (scope->names.count(name)) {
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
    scope->names[name] = {};
    if (name != "SYSPRINT" && !find(item, "PRINT")) // SYSPRINT always has it
      error(item.name.loc,
            "files without the attribute PRINT are not supported yet");
    return;
  }

  std::optional<Type> type = declaredType(item);
  // After an error, a type is assumed so that the name is known.
  typed::Variable *variable =
      newVariable(procedure(), name, type.value_or(Type::floating(false, 6)));
  scope->names[name].variable = variable;
  if (!type)
    return;
  const auto *character = find(item, "CHARACTER");
  const auto *initial = find(item, "INITIAL");
  const syntax::Expression *length =
      type->adjustable ? &character->arguments[0] : nullptr;
  bool anyLength = length && length->kind == syntax::Expression::Asterisk;
  if (length)
    variable->length =
        newVariable(procedure(), "(length)", Type::fixed(true, 31));

  if (llvm::is_contained(scope->parameters, name)) {
    variable->storage = typed::Variable::Parameter;
    for (const char *wrong : {"AUTOMATIC", "INITIAL", "STATIC"})
      if (const auto *attribute = find(item, wrong))
        error(attribute->name.loc, llvm::Twine("a parameter cannot have the "
                                               "attribute ") +
                                       wrong);
    if (length && !anyLength)
      error(length->loc, "the length of a parameter has to be a whole number "
                         "or '*'");
    return;
  }
  if (find(item, "STATIC")) {
    variable->storage = typed::Variable::Static;
    if (find(item, "AUTOMATIC"))
      error(item.name.loc,
            "the attributes STATIC and AUTOMATIC contradict each other");
    if (length)
      error(length->loc,
            "the length of a STATIC variable has to be a whole number");
  } else if (anyLength) {
    error(length->loc, "only a parameter can have the length '*'");
  } else if (length) {
    variable->storage = typed::Variable::Dynamic;
  }
  bool calculated = variable->storage == typed::Variable::Dynamic;
  if (initial || calculated)
    scope->setups.push_back({variable, initial, calculated ? length : nullptr});
}

// DECLARE name ENTRY(...) RETURNS(...), for a parameter or an inner procedure.
void Analyzer::declareEntry(const syntax::Declare::Item &item) {
  const std::string &name = item.name.text;
  const syntax::Declare::Attribute *returns = find(item, "RETURNS");
  for (const syntax::Declare::Attribute &attribute : item.attributes)
    if (attribute.name.text != "ENTRY" && attribute.name.text != "RETURNS" &&
        attribute.name.text != "INTERNAL")
      error(attribute.name.loc,
            "an entry cannot have the attribute " + attribute.name.text);
  typed::Entry declared = entry(name, find(item, "ENTRY"), returns);
  if (scope->names.count(name) && !scope->names[name].procedure) {
    error(item.name.loc, name + " is declared twice");
    return;
  }
  if (llvm::is_contained(scope->parameters, name)) {
    typed::Variable *variable =
        newVariable(procedure(), name, Type{.kind = Type::Entry});
    variable->storage = typed::Variable::Parameter;
    variable->entry = std::move(declared);
    scope->names[name].variable = variable;
    return;
  }
  scope->entries.push_back({&item, std::move(declared), returns != nullptr});
}

// An inner procedure needs no declaration, but it has to agree if there is one.
void Analyzer::checkEntries() {
  for (const Scope::DeclaredEntry &declared : scope->entries) {
    const std::string &name = declared.item->name.text;
    Loc loc = declared.item->name.loc;
    auto found = scope->names.find(name);
    if (found == scope->names.end() || !found->second.procedure) {
      error(loc, "there is no procedure " + name +
                     " in this block, and procedures in other files are not "
                     "supported yet");
      continue;
    }
    const typed::Entry &actual = found->second.procedure->entry;
    if (declared.entry.hasParameters &&
        declared.entry.parameters.size() != actual.parameters.size())
      error(loc, name + " is declared with " +
                     llvm::Twine(declared.entry.parameters.size()) +
                     " parameters, but the procedure has " +
                     llvm::Twine(actual.parameters.size()));
    if (declared.hasResult && !(declared.entry.result == actual.result))
      error(loc, name + " is declared with the result " +
                     declared.entry.result.text() +
                     ", but the procedure returns " + actual.result.text());
  }
}

// A procedure has to agree with the parameter it is given to: its result would
// overwrite other memory if it is longer. A parameter without RETURNS can stand
// for any procedure, as long as only CALL uses it.
void Analyzer::checkEntryArguments() {
  // What a parameter is passed on to can use the result too.
  for (bool changed = true; changed;) {
    changed = false;
    for (const EntryArgument &argument : entryArguments)
      if (argument.variable && usedResults.count(argument.parameter))
        changed |= usedResults.insert(argument.variable).second;
  }
  for (const EntryArgument &argument : entryArguments) {
    const typed::Entry &wanted = argument.parameter->entry;
    const typed::Entry &given = argument.procedure ? argument.procedure->entry
                                                   : argument.variable->entry;
    const std::string &name =
        argument.procedure ? argument.procedure->name : argument.variable->name;
    bool isUsed = usedResults.count(argument.parameter);
    if ((isUsed || (wanted.hasResult && given.hasResult)) &&
        !(wanted.result == given.result))
      error(argument.loc, "the parameter " + argument.parameter->name +
                              " needs a procedure that returns " +
                              wanted.result.text() + ", but " + name +
                              " returns " + given.result.text());
    // The parameters of a procedure itself are always known.
    if (!wanted.hasParameters || (argument.variable && !given.hasParameters))
      continue;
    // As in a direct call, too many arguments do no harm.
    size_t count = given.parameters.size();
    if (count > wanted.parameters.size()) {
      error(argument.loc, name + " needs " + llvm::Twine(count) +
                              (count == 1 ? " argument" : " arguments") +
                              ", but the parameter " +
                              argument.parameter->name + " gives only " +
                              llvm::Twine(wanted.parameters.size()));
      continue;
    }
    for (size_t i = 0; i < count; ++i) {
      const std::optional<Type> &from = wanted.parameters[i],
                                &to = given.parameters[i];
      if (!from || !to || *from == *to)
        continue;
      // CHARACTER(*) takes texts of every length.
      if (to->adjustable && from->kind == Type::Character &&
          from->varying == to->varying)
        continue;
      error(argument.loc, "the parameter " + argument.parameter->name +
                              " gives " + from->text() + " as argument " +
                              llvm::Twine(i + 1) + ", but " + name + " needs " +
                              to->text());
    }
  }
}

typed::Entry Analyzer::entry(const std::string &name,
                             const syntax::Declare::Attribute *entry,
                             const syntax::Declare::Attribute *returns) {
  typed::Entry result;
  result.result = defaultType(name);
  result.hasParameters = entry && entry->hasTypes;
  result.hasResult = returns;
  auto type = [&](const syntax::Declare::Attribute &attribute,
                  const std::vector<syntax::Declare::Attribute> &attributes)
      -> std::optional<Type> {
    syntax::Declare::Item item{{attribute.name.loc, "X"}, attributes};
    if (find(item, "ENTRY") || find(item, "RETURNS"))
      return Type{.kind = Type::Entry};
    return declaredType(item);
  };
  if (result.hasParameters)
    for (const auto &attributes : entry->types)
      result.parameters.push_back(
          attributes.empty() ? std::nullopt : type(*entry, attributes));
  if (returns) {
    if (returns->types.size() != 1 || returns->types[0].empty()) {
      error(returns->name.loc,
            "RETURNS needs the attributes of one value, as in RETURNS(FIXED "
            "BINARY)");
      return result;
    }
    if (auto known = type(*returns, returns->types[0])) {
      if (known->kind == Type::Entry || known->adjustable)
        error(returns->name.loc, "this result is not supported yet");
      else
        result.result = *known;
    }
  }
  return result;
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

std::optional<Type>
Analyzer::declaredCharacter(const syntax::Declare::Item &item) {
  const syntax::Declare::Attribute *character = find(item, "CHARACTER");
  for (const syntax::Declare::Attribute &attribute : item.attributes) {
    StringRef name = attribute.name.text;
    if (name == "FIXED" || name == "FLOAT" || name == "BINARY" ||
        name == "DECIMAL" || name == "REAL") {
      error(attribute.name.loc,
            "the attributes CHARACTER and " + name + " contradict each other");
      return std::nullopt;
    }
  }
  if (character->arguments.size() != 1) {
    error(character->name.loc, "CHARACTER needs a length, as in CHARACTER(10)");
    return std::nullopt;
  }
  const syntax::Expression &argument = character->arguments[0];
  std::optional<int> length = ::wholeNumber(argument);
  if (!length) { // calculated when the program runs
    Type type = Type::character(Type::maxLength, find(item, "VARYING"));
    type.adjustable = true;
    return type;
  }
  if (*length < 1 || *length > Type::maxLength) {
    error(argument.loc,
          "the length has to be from 1 to " + llvm::Twine(Type::maxLength));
    return std::nullopt;
  }
  return Type::character(*length, find(item, "VARYING"));
}

std::optional<Type> Analyzer::declaredType(const syntax::Declare::Item &item) {
  if (find(item, "CHARACTER"))
    return declaredCharacter(item);
  if (const auto *varying = find(item, "VARYING")) {
    error(varying->name.loc, "VARYING needs CHARACTER");
    return std::nullopt;
  }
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
  for (auto [first, second] :
       {std::pair("FIXED", "FLOAT"), std::pair("BINARY", "DECIMAL")})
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

bool Analyzer::precision(const syntax::Declare::Attribute &attribute,
                         Type &type) {
  std::vector<int> numbers;
  for (const syntax::Expression &argument : attribute.arguments) {
    std::optional<int> number = ::wholeNumber(argument);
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

void Analyzer::initialize(typed::Variable *variable,
                          const syntax::Declare::Attribute &initial) {
  if (initial.arguments.size() != 1) {
    error(initial.name.loc, "INITIAL needs exactly one value here");
    return;
  }
  const syntax::Expression *value = &initial.arguments[0];
  if (value->kind == syntax::Expression::Prefix && value->text != "^")
    value = &value->operands[0];
  if (value->kind != syntax::Expression::Number &&
      value->kind != syntax::Expression::String &&
      value->kind != syntax::Expression::Bits) {
    error(value->loc, "INITIAL needs a constant");
    return;
  }
  assign({variable}, expression(initial.arguments[0]));
}

typed::Variable *Analyzer::newVariable(typed::Procedure *owner,
                                       const std::string &name, Type type) {
  owner->variables.push_back(std::make_unique<typed::Variable>());
  typed::Variable *result = owner->variables.back().get();
  result->name = name;
  result->type = type;
  result->owner = owner;
  return result;
}

typed::Variable *Analyzer::use(typed::Variable *variable) {
  if (variable->owner != procedure()) {
    variable->captured = true;
    if (variable->length)
      variable->length->captured = true;
  }
  return variable;
}

// A variable that is not declared is legal and gets its default attributes. It
// belongs to the main procedure.
typed::Variable *Analyzer::findVariable(const std::string &name, Loc loc) {
  Meaning *found = lookUp(name);
  if (!found) {
    Type type = defaultType(name);
    diagnostics.warning(loc,
                        name + " is not declared, so it is " +
                            (type.kind == Type::Fixed ? "FIXED BINARY(15)"
                                                      : "FLOAT DECIMAL(6)"));
    Scope *outermost = scope;
    while (outermost->outer)
      outermost = outermost->outer;
    return use(outermost->names[name].variable =
                   newVariable(outermost->procedure, name, type));
  }
  if (!found->variable)
    return error(loc, name +
                          (found->label       ? " is a label"
                           : found->procedure ? " is a procedure"
                                              : " is a file") +
                          ", not a variable");
  return use(found->variable);
}

typed::ExpressionPtr Analyzer::toType(ExpressionPtr value, const Type &type) {
  if (type.kind == Type::Character)
    return toCharacter(std::move(value));
  value = toNumber(std::move(value));
  return value ? convert(std::move(value), type) : nullptr;
}

void Analyzer::assign(typed::Assign target, ExpressionPtr value) {
  if (!value)
    return;
  target.value = toType(std::move(value), target.target->type);
  if (target.value)
    add(std::move(target));
}

const typed::Variable *Analyzer::save(const char *name, ExpressionPtr value) {
  Type type = value->type;
  type.varying |= type.adjustable; // to keep the length
  type.adjustable = false;
  const typed::Variable *saved = newVariable(procedure(), name, type);
  add(typed::Assign{saved, std::move(value)});
  return saved;
}

std::optional<typed::Assign>
Analyzer::target(const syntax::Expression &target) {
  if (!target.operands.empty()) {
    if (target.text == "SUBSTR" && !lookUp(target.text))
      return substringTarget(target);
    error(target.loc, target.text + " is not an array");
    return std::nullopt;
  }
  const typed::Variable *variable = findVariable(target.text, target.loc);
  if (!variable)
    return std::nullopt;
  if (variable->type.kind == Type::Entry) {
    error(target.loc, target.text + " is a procedure, not a variable");
    return std::nullopt;
  }
  return typed::Assign{variable};
}

// SUBSTR(variable, start, length) = ...
std::optional<typed::Assign>
Analyzer::substringTarget(const syntax::Expression &target) {
  size_t count = target.operands.size();
  if (count != 2 && count != 3) {
    error(target.loc, "SUBSTR needs two or three arguments");
    return std::nullopt;
  }
  const syntax::Expression &text = target.operands[0];
  if (text.kind != syntax::Expression::Reference || !text.operands.empty()) {
    error(text.loc, "SUBSTR needs a variable here, because it is changed");
    return std::nullopt;
  }
  typed::Assign result{findVariable(text.text, text.loc), nullptr};
  result.start = wholeNumber(target.operands[1]);
  if (count == 3)
    result.length = wholeNumber(target.operands[2]);
  if (!result.target || !result.start || (count == 3 && !result.length))
    return std::nullopt;
  if (result.target->type.kind != Type::Character) {
    error(text.loc, text.text + " is not a CHARACTER variable");
    return std::nullopt;
  }
  return result;
}

void Analyzer::operator()(const syntax::Assign &assign) {
  ExpressionPtr value = expression(assign.value);
  std::vector<typed::Assign> targets;
  for (const syntax::Expression &source : assign.targets)
    if (auto result = target(source))
      targets.push_back(std::move(*result));
  if (!value || targets.empty())
    return;
  // The value is calculated once, and each variable gets its own conversion.
  if (targets.size() > 1) {
    Loc loc = value->loc;
    const typed::Variable *saved = save("(value)", std::move(value));
    for (typed::Assign &target : targets)
      this->assign(std::move(target), load(saved, loc));
    return;
  }
  this->assign(std::move(targets[0]), std::move(value));
}

void Analyzer::operator()(const syntax::GoTo &jump) {
  const std::string &name = jump.label.text;
  const Meaning *found = lookUp(name);
  if (!found || !found->label) {
    error(jump.label.loc, "there is no label " + name);
    return;
  }
  typed::Label *label = found->label;
  if (label->owner != procedure()) {
    label->fromProcedure = true;
    label->block->isTarget = true;
  } else if (label->block != scope->block) {
    label->fromBlock = true;
    label->block->isTarget = true;
  }
  const auto &inside = found->loops;
  if (inside.size() > loops.size() ||
      !std::equal(inside.begin(), inside.end(), loops.begin()))
    error(jump.label.loc, "GO TO cannot lead into the loop around " + name);
  add(typed::GoTo{label});
}

void Analyzer::operator()(const syntax::Call &source) {
  const std::string &name = source.procedure.text;
  const Meaning *callee = lookUp(name);
  if (!callee ||
      !(callee->procedure ||
        (callee->variable && callee->variable->type.kind == Type::Entry))) {
    error(source.procedure.loc,
          callee ? name + " is not a procedure"
                 : "there is no procedure " + name +
                       ", and procedures in other files are not supported yet");
    return;
  }
  if (ExpressionPtr result = call(source.procedure, *callee))
    add(typed::CallStatement{std::move(result)});
}

void Analyzer::operator()(const syntax::Return &source) {
  typed::Return result;
  if (source.value) {
    ExpressionPtr value = expression(*source.value);
    if (!procedure()->outer)
      diagnostics.warning(source.value->loc,
                          "the main procedure returns no value, so this one is "
                          "ignored");
    else if (value)
      result.value = toType(std::move(value), procedure()->entry.result);
  }
  add(std::move(result));
}

void Analyzer::operator()(const syntax::If &branch) {
  ExpressionPtr condition = this->condition(branch.condition);
  typed::Body thenBody = body(branch.thenBody);
  typed::Body elseBody = body(branch.elseBody);
  if (condition)
    add(typed::If{std::move(condition), std::move(thenBody),
                  std::move(elseBody)});
}

void Analyzer::operator()(const syntax::Group &group) {
  bool simple = !group.condition && !group.variable;
  if (simple) {
    typed::Body statements = body(group.body);
    std::move(statements.begin(), statements.end(),
              std::back_inserter(*current));
    return;
  }

  typed::Loop loop;
  if (group.condition)
    loop.specifications.push_back({{}, condition(*group.condition), true, {}});
  if (group.variable)
    if (auto variable = target(*group.variable)) {
      if (variable->start)
        error(group.variable->loc, "SUBSTR as the variable of a loop is not "
                                   "supported yet");
      for (const syntax::Group::Specification &source : group.specifications)
        if (auto result = specification(variable->target, source))
          loop.specifications.push_back(std::move(*result));
    }
  loops.push_back(&group);
  loop.body = body(group.body);
  loops.pop_back();
  add(std::move(loop));
}

static bool isConstant(const syntax::Expression &value) {
  if (value.kind == syntax::Expression::Prefix)
    return value.text != "^" && isConstant(value.operands[0]);
  return value.kind == syntax::Expression::Number;
}

static bool isNegative(const syntax::Expression &constant) {
  return constant.kind == syntax::Expression::Prefix &&
         (constant.text == "-") != isNegative(constant.operands[0]);
}

// The manual explains the steps under "DO", GC28-8201, part II, section J.
std::optional<typed::Loop::Specification>
Analyzer::specification(const typed::Variable *variable,
                        const syntax::Group::Specification &source) {
  typed::Loop::Specification result;
  result.repeats = source.to || source.by;

  // The limit and the step are calculated once, before the first round. These
  // functions return their value for each use.
  using Use = std::function<ExpressionPtr()>;
  auto calculateOnce = [&](const char *name,
                           const syntax::Expression &value) -> Use {
    ExpressionPtr number = expression(value);
    if (number && isConstant(value))
      return [this, &value] { return expression(value); };
    if (number)
      number = toNumber(std::move(number));
    if (!number)
      return {};
    const typed::Variable *saved = save(name, std::move(number));
    return [saved, loc = value.loc] { return load(saved, loc); };
  };
  Use to, by;
  bool valid = true;
  result.start = collect([&] {
    ExpressionPtr from = expression(source.from);
    if (source.to)
      valid &= bool(to = calculateOnce("(limit)", *source.to));
    if (source.by)
      valid &= bool(by = calculateOnce("(step)", *source.by));
    valid &= from != nullptr;
    assign({variable}, std::move(from));
  });
  if (source.condition) {
    result.condition = condition(*source.condition);
    valid &= result.condition != nullptr;
  }
  if (!valid)
    return std::nullopt;

  Loc loc = source.from.loc;
  auto constant = [&](int64_t value) {
    ExpressionPtr result =
        make(Operation::Constant, Type::fixed(false, 1), loc);
    result->integer = value;
    return result;
  };
  if (result.repeats)
    result.next = collect([&] {
      assign({variable}, arithmetic(Operation::Add, loc, load(variable, loc),
                                    by ? by() : constant(1)));
    });
  if (!to)
    return result;

  // A negative step counts down to the limit.
  auto within = [&](Operation operation) {
    return comparison(operation, loc, load(variable, loc), to());
  };
  ExpressionPtr limit;
  if (!by || isConstant(*source.by)) {
    bool down = by && isNegative(*source.by);
    limit = within(down ? Operation::GreaterEqual : Operation::LessEqual);
  } else {
    auto step = [&](Operation operation) {
      return comparison(operation, loc, by(), constant(0));
    };
    limit = logical(Operation::Or, loc,
                    logical(Operation::And, loc, step(Operation::GreaterEqual),
                            within(Operation::LessEqual)),
                    logical(Operation::And, loc, step(Operation::Less),
                            within(Operation::GreaterEqual)));
  }
  result.condition = result.condition
                         ? logical(Operation::And, loc, std::move(limit),
                                   std::move(result.condition))
                         : std::move(limit);
  return result;
}

void Analyzer::operator()(const syntax::Display &display) {
  ExpressionPtr message = expression(display.message);
  if (!message)
    return;
  message = toCharacter(std::move(message));
  // The limit of PL/I (F), manual C28-8201. The runtime applies it.
  if (message->type.length > 126 && !message->type.varying &&
      !message->type.adjustable)
    diagnostics.warning(message->loc,
                        "DISPLAY shows only the first 126 characters");
  add(typed::Display{std::move(message)});
}

void Analyzer::operator()(const syntax::Put &put) {
  std::optional<unsigned> file = findFile(put);
  // SKIP takes effect before the list, wherever it is written.
  if (put.skip) {
    ExpressionPtr lines;
    if (put.lines) {
      lines = expression(*put.lines);
      if (lines)
        lines = toNumber(std::move(lines));
    } else {
      lines = make(Operation::Constant, Type::fixed(false, 1), loc);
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
        add(typed::PutSkip{*file, std::move(lines)});
    }
  }
  for (const syntax::Expression &item : put.items) {
    ExpressionPtr value = expression(item);
    if (value && file)
      add(typed::PutList{*file, toListItem(std::move(value))});
  }
}

// Returns the index in Program::files. A file is added at its first use, so
// files that are only declared are never created.
std::optional<unsigned> Analyzer::findFile(const syntax::Put &put) {
  // Without FILE, PUT writes to SYSPRINT, which needs no declaration.
  std::string name = put.file ? put.file->text : "SYSPRINT";
  const Meaning *found = lookUp(name);
  if (found && (found->variable || found->label || found->procedure)) {
    error(put.file ? put.file->loc : loc, name + " is not a file");
    return std::nullopt;
  }
  if (name != "SYSPRINT" && !found) {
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
      diagnostics.warning(put.file->loc, "the files " + program.files[i].name +
                                             " and " + name +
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
