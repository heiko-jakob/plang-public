// Expressions: the type of every value, and the conversions PL/I makes. The
// rules are in the manual GC28-8201, chapter 4 and part II, sections F and G.
#include "Sema/Analyzer.h"
#include "llvm/ADT/APFloat.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/Support/Error.h"
#include <cmath>

using namespace plang;
using llvm::StringRef;
using typed::Expression;

typed::ExpressionPtr Analyzer::make(Operation operation, Type type, Loc loc,
                                    ExpressionPtr first, ExpressionPtr second) {
  auto result = std::make_unique<Expression>();
  result->operation = operation;
  result->type = type;
  result->loc = loc;
  if (first)
    result->operands.push_back(std::move(first));
  if (second)
    result->operands.push_back(std::move(second));
  return result;
}

typed::ExpressionPtr Analyzer::load(const typed::Variable *variable, Loc loc) {
  ExpressionPtr result = make(Operation::Load, variable->type, loc);
  result->variable = variable;
  return result;
}

typed::ExpressionPtr Analyzer::convert(ExpressionPtr value, Type type) {
  if (value->type == type)
    return value;
  // Simple constants are converted here. This keeps the typed tree short, and
  // as in F, 1E-1 has the full precision of the variable it is assigned to.
  if (value->operation == Operation::Constant) {
    bool toFloat = type.kind == Type::Float;
    if (toFloat && value->type.kind == Type::Fixed)
      value->real = double(value->integer) /
                    std::pow(value->type.binary ? 2 : 10, value->type.scale);
    if (toFloat || (value->type.isInteger() && type.isInteger() &&
                    std::abs(value->integer) <= INT32_MAX)) {
      value->type = type;
      return value;
    }
  }
  Loc loc = value->loc;
  return make(Operation::Convert, type, loc, std::move(value));
}

typed::ExpressionPtr Analyzer::toBase(ExpressionPtr value, const Type &type) {
  Type target = converted(value->type, type.kind, type.binary);
  return convert(std::move(value), target);
}

// Binary values become decimal first.
typed::ExpressionPtr Analyzer::toCharacter(ExpressionPtr value) {
  Type type = characterType(value->type);
  if (value->type.isArithmetic()) {
    Type decimal = converted(value->type, value->type.kind, false);
    value = convert(std::move(value), decimal);
  }
  return convert(std::move(value), type);
}

// PUT LIST writes bits with quotes and a B.
typed::ExpressionPtr Analyzer::toListItem(ExpressionPtr value) {
  if (value->type.kind != Type::Bit)
    return toCharacter(std::move(value));
  return convert(std::move(value), Type::character(4));
}

// A bit string becomes a whole binary number.
typed::ExpressionPtr Analyzer::toNumber(ExpressionPtr value) {
  if (value->type.kind == Type::Character)
    return error(value->loc, "text cannot be converted to a number yet");
  if (value->type.kind == Type::Bit)
    return convert(std::move(value), Type::fixed(true, 31));
  return value;
}

typed::ExpressionPtr Analyzer::expression(const syntax::Expression &source) {
  switch (source.kind) {
  case syntax::Expression::String: {
    ExpressionPtr result = make(
        Operation::Constant, Type::character(source.text.size()), source.loc);
    result->text = source.text;
    return result;
  }
  case syntax::Expression::Bits: {
    if (source.text != "0" && source.text != "1")
      return error(source.loc, "only the bit constants '0'B and '1'B are "
                               "supported so far");
    ExpressionPtr result = make(Operation::Constant, Type::bit(1), source.loc);
    result->integer = source.text == "1";
    return result;
  }
  case syntax::Expression::Asterisk:
    return error(source.loc, "'*' is not possible here");
  case syntax::Expression::Number:
    return number(source);
  case syntax::Expression::Reference:
    return reference(source);
  case syntax::Expression::Prefix:
    return prefix(source);
  case syntax::Expression::Infix:
    return infix(source);
  }
  llvm_unreachable("unknown kind of expression");
}

// The way a constant is written gives its type: 2.50 is FIXED DECIMAL(3,2),
// 101B is FIXED BINARY(3), and 1E3 is FLOAT DECIMAL(1).
typed::ExpressionPtr Analyzer::number(const syntax::Expression &source) {
  StringRef text = source.text;
  bool binary = text.consume_back("B");
  auto [mantissa, exponent] = text.split('E');
  auto [whole, fraction] = mantissa.split('.');
  bool isFloat = text.contains('E');
  std::string digits = (whole + fraction).str();

  if (binary && StringRef(digits).find_first_not_of("01") != StringRef::npos)
    return error(source.loc, "a binary constant has only the digits 0 and 1");
  int most = maxPrecision(isFloat ? Type::Float : Type::Fixed, binary);
  if (int(digits.size()) > most)
    return error(source.loc, llvm::Twine("this constant has more than ") +
                                 llvm::Twine(most) + " digits");

  if (!isFloat) {
    ExpressionPtr result =
        make(Operation::Constant,
             Type::fixed(binary, digits.size(), fraction.size()), source.loc);
    StringRef(digits).getAsInteger(binary ? 2 : 10, result->integer);
    return result;
  }

  ExpressionPtr result = make(
      Operation::Constant, Type::floating(binary, digits.size()), source.loc);
  int power = 0;
  exponent.consume_front("+");
  bool valid = !exponent.getAsInteger(10, power) && std::abs(power) < 10000;
  if (valid && binary) {
    int64_t value;
    StringRef(digits).getAsInteger(2, value);
    result->real = std::ldexp(double(value), power - int(fraction.size()));
  } else if (valid) {
    llvm::APFloat value(llvm::APFloat::IEEEdouble());
    consumeError(
        value
            .convertFromString(digits + "E" +
                                   std::to_string(power - int(fraction.size())),
                               llvm::APFloat::rmNearestTiesToEven)
            .takeError());
    result->real = value.convertToDouble();
  }
  if (!valid || std::isinf(result->real))
    return error(source.loc, "this constant is too large");
  return result;
}

typed::ExpressionPtr Analyzer::reference(const syntax::Expression &source) {
  const Meaning *found = lookUp(source.text);
  if (found &&
      (found->procedure ||
       (found->variable && found->variable->type.kind == Type::Entry))) {
    if (found->variable)
      usedResults.insert(found->variable);
    return call(source, *found);
  }
  if (source.operands.empty()) {
    const typed::Variable *variable = findVariable(source.text, source.loc);
    return variable ? load(variable, source.loc) : nullptr;
  }
  if (found)
    return error(source.loc,
                 source.text + " is neither an array nor a function");
  return builtin(source);
}

typed::ExpressionPtr Analyzer::call(const syntax::Expression &source,
                                    const Meaning &callee) {
  const typed::Entry &entry =
      callee.procedure ? callee.procedure->entry : callee.variable->entry;
  bool known = callee.procedure || entry.hasParameters;
  size_t given = source.operands.size(), needed = entry.parameters.size();
  if (known && given < needed)
    return error(source.loc, source.text + " needs " + llvm::Twine(needed) +
                                 (needed == 1 ? " argument" : " arguments"));
  if (known && given > needed) // legal in PL/I (F)
    diagnostics.warning(source.operands[needed].loc,
                        source.text + " has only " + llvm::Twine(needed) +
                            (needed == 1 ? " parameter" : " parameters") +
                            ", so this argument is ignored");

  ExpressionPtr result = make(Operation::Call, entry.result, source.loc);
  result->procedure = callee.procedure;
  if (callee.variable)
    result->variable = use(callee.variable);
  bool valid = true;
  for (size_t i = 0; i < given; ++i) {
    ExpressionPtr value =
        argument(source.operands[i],
                 known && i < needed ? entry.parameters[i] : std::nullopt);
    valid &= value != nullptr;
    if (value && value->operation == Operation::EntryValue &&
        callee.procedure && i < needed)
      entryArguments.push_back({callee.procedure->parameters[i],
                                value->procedure, value->variable, value->loc});
    if (!known || i < needed)
      result->operands.push_back(std::move(value));
  }
  return valid ? std::move(result) : nullptr;
}

// The procedure itself, if it is given as an argument without parentheses.
typed::ExpressionPtr Analyzer::entryArgument(const syntax::Expression &source) {
  if (source.kind != syntax::Expression::Reference ||
      !source.operands.empty() || source.inParentheses)
    return nullptr;
  const Meaning *found = lookUp(source.text);
  if (!found)
    return nullptr;
  ExpressionPtr result =
      make(Operation::EntryValue, Type{.kind = Type::Entry}, source.loc);
  result->procedure = found->procedure;
  if (found->variable && found->variable->type.kind == Type::Entry)
    result->variable = use(found->variable);
  return result->procedure || result->variable ? std::move(result) : nullptr;
}

// An argument is passed by reference if it is a variable of the right type.
// Otherwise the parameter gets a converted copy. Without a type, the argument
// is passed as it is.
typed::ExpressionPtr Analyzer::argument(const syntax::Expression &source,
                                        const std::optional<Type> &type) {
  if (!type || type->kind == Type::Entry) {
    if (ExpressionPtr result = entryArgument(source))
      return result;
    if (type)
      return error(source.loc, "expected the name of a procedure here");
  }

  ExpressionPtr value = expression(source);
  if (!value)
    return nullptr;
  const Type &from = value->type;
  Type to = type.value_or(from);
  bool isVariable =
      value->operation == Operation::Load && !source.inParentheses;
  bool anyText = to.adjustable && from.kind == Type::Character &&
                 to.varying == from.varying;
  if (isVariable && (from == to || anyText)) {
    value->operation = Operation::Reference;
    return value;
  }
  // The manual, chapter 12: CHARACTER(*) gets the highest length of a varying
  // text, not the current one. PL/I (F) does the same for expressions.
  if (to.adjustable && !to.varying && from.varying && !from.adjustable) {
    Type longest = Type::character(from.length);
    value = make(Operation::Convert, longest, source.loc, std::move(value));
  }
  value = toType(std::move(value), to);
  if (!value)
    return nullptr;
  return make(Operation::Copy, to, source.loc, std::move(value));
}

// Built-in functions of PL/I (F) that Plang does not know yet.
static bool isLaterBuiltin(StringRef name) {
  static const llvm::StringSet<> names = {
      "ADD",      "ADDR",    "ALLOCATION", "ALL",       "ANY",       "ATAN",
      "ATAND",    "ATANH",   "BINARY",     "BIN",       "BIT",       "BOOL",
      "CEIL",     "CHAR",    "COMPLETION", "COMPLEX",   "CPLX",      "CONJG",
      "COS",      "COSD",    "COSH",       "COUNT",     "DATAFIELD", "DATE",
      "DECIMAL",  "DEC",     "DIM",        "DIVIDE",    "EMPTY",     "ERF",
      "ERFC",     "EXP",     "FIXED",      "FLOAT",     "FLOOR",     "HBOUND",
      "HIGH",     "IMAG",    "LBOUND",     "LINENO",    "LOG",       "LOG10",
      "LOG2",     "LOW",     "MULTIPLY",   "NULL",      "NULLO",     "OFFSET",
      "ONCHAR",   "ONCODE",  "ONCOUNT",    "ONFILE",    "ONKEY",     "ONLOC",
      "ONSOURCE", "POINTER", "POLY",       "PRECISION", "PRIORITY",  "PROD",
      "REAL",     "REPEAT",  "ROUND",      "SIN",       "SIND",      "SINH",
      "SQRT",     "STATUS",  "STRING",     "SUM",       "TAN",       "TAND",
      "TANH",     "TIME",    "TRANSLATE",  "TRUNC",     "UNSPEC",    "VERIFY"};
  return names.contains(name);
}

typed::ExpressionPtr Analyzer::builtin(const syntax::Expression &source) {
  const std::string &name = source.text;
  if (name == "INDEX" || name == "LENGTH" || name == "SUBSTR")
    return stringBuiltin(source);
  enum { None, Abs, Sign, Mod, Min, Max };
  int function = llvm::StringSwitch<int>(name)
                     .Case("ABS", Abs)
                     .Case("SIGN", Sign)
                     .Case("MOD", Mod)
                     .Case("MIN", Min)
                     .Case("MAX", Max)
                     .Default(None);
  if (function == None)
    return error(source.loc,
                 isLaterBuiltin(name)
                     ? "the built-in function " + name + " is not supported yet"
                     : name + " is not declared");

  std::vector<ExpressionPtr> values;
  for (const syntax::Expression &operand : source.operands) {
    ExpressionPtr value = expression(operand);
    if (value)
      value = toNumber(std::move(value));
    if (!value)
      return nullptr;
    values.push_back(std::move(value));
  }
  bool single = function == Abs || function == Sign;
  if (single            ? values.size() != 1
      : function == Mod ? values.size() != 2
                        : values.size() < 2)
    return error(source.loc,
                 name + " needs " +
                     (single            ? "one argument"
                      : function == Mod ? "two arguments"
                                        : "at least two arguments"));

  Type type = values[0]->type;
  if (function == Sign)
    return make(Operation::Sign, Type::fixed(true, 15), source.loc,
                std::move(values[0]));
  if (function == Abs) {
    if (type.kind == Type::Fixed)
      type.precision =
          std::min(type.precision + 1, maxPrecision(type.kind, type.binary));
    return make(Operation::Absolute, type, source.loc, std::move(values[0]));
  }

  // All arguments get the same base and scale.
  for (const ExpressionPtr &value : values) {
    Type other = value->type;
    convertOperands(type, other);
  }
  for (ExpressionPtr &value : values)
    value = toBase(std::move(value), type);
  if (function == Mod) {
    type = modType(values[0]->type, values[1]->type);
    if (type.kind == Type::Float)
      for (ExpressionPtr &value : values)
        value = convert(std::move(value), type);
    return make(Operation::Mod, type, source.loc, std::move(values[0]),
                std::move(values[1]));
  }
  type = values[0]->type;
  for (const ExpressionPtr &value : values)
    type = highestType(type, value->type);
  ExpressionPtr result =
      make(function == Min ? Operation::Minimum : Operation::Maximum, type,
           source.loc);
  for (ExpressionPtr &value : values)
    result->operands.push_back(convert(std::move(value), type));
  return result;
}

typed::ExpressionPtr Analyzer::wholeNumber(const syntax::Expression &source) {
  ExpressionPtr value = expression(source);
  if (value)
    value = toNumber(std::move(value));
  if (!value)
    return nullptr;
  return convert(std::move(value), Type::fixed(true, 31));
}

// INDEX, LENGTH and SUBSTR. The manual describes them in part II, section G.
typed::ExpressionPtr Analyzer::stringBuiltin(const syntax::Expression &source) {
  const std::string &name = source.text;
  size_t count = source.operands.size();
  if (name == "LENGTH"  ? count != 1
      : name == "INDEX" ? count != 2
                        : count != 2 && count != 3)
    return error(source.loc, name + (name == "LENGTH"  ? " needs one argument"
                                     : name == "INDEX" ? " needs two arguments"
                                                       : " needs two or three "
                                                         "arguments"));

  // Binary numbers would become bit strings. INDEX converts everything to
  // characters if one of its arguments is a text or a decimal number.
  auto isBit = [](const ExpressionPtr &value) {
    return value->type.kind == Type::Bit ||
           (value->type.isArithmetic() && value->type.binary);
  };
  ExpressionPtr text = expression(source.operands[0]);
  ExpressionPtr second = name == "INDEX"    ? expression(source.operands[1])
                         : name == "SUBSTR" ? wholeNumber(source.operands[1])
                                            : nullptr;
  if (!text || (count > 1 && !second))
    return nullptr;
  if (isBit(text) && (name != "INDEX" || isBit(second)))
    return error(text->loc, "bit strings are not supported yet, so " + name +
                                " needs a text");
  text = toCharacter(std::move(text));
  Type type = text->type;
  if (name == "LENGTH")
    return make(Operation::Length, Type::fixed(true, 15), source.loc,
                std::move(text));
  if (name == "INDEX")
    return make(Operation::Index, Type::fixed(true, 15), source.loc,
                std::move(text), toCharacter(std::move(second)));

  if (second->operation == Operation::Constant && !type.adjustable)
    type.length =
        std::clamp<int64_t>(type.length - second->integer + 1, 0, type.length);
  ExpressionPtr length;
  if (count == 3) {
    length = wholeNumber(source.operands[2]);
    if (!length)
      return nullptr;
    if (length->operation == Operation::Constant) {
      type.length = std::clamp<int64_t>(length->integer, 0, type.length);
      type.adjustable = false;
    }
  }
  type.varying = true;
  ExpressionPtr result = make(Operation::Substring, type, source.loc,
                              std::move(text), std::move(second));
  if (length)
    result->operands.push_back(std::move(length));
  return result;
}

typed::ExpressionPtr Analyzer::prefix(const syntax::Expression &source) {
  ExpressionPtr operand = expression(source.operands[0]);
  if (!operand)
    return nullptr;
  if (source.text == "^") {
    if (operand->type.kind != Type::Bit)
      return error(source.loc,
                   "bit strings are not supported yet, so ^ needs a "
                   "comparison");
    return make(Operation::Not, Type::bit(1), source.loc, std::move(operand));
  }
  operand = toNumber(std::move(operand));
  if (!operand || source.text == "+")
    return operand;
  Type type = operand->type;
  return make(Operation::Negate, type, source.loc, std::move(operand));
}

typed::ExpressionPtr Analyzer::infix(const syntax::Expression &source) {
  ExpressionPtr left = expression(source.operands[0]);
  ExpressionPtr right = expression(source.operands[1]);
  if (!left || !right)
    return nullptr;
  enum Group { Arithmetic, Comparison, Logical, Text };
  auto [group, operation] =
      llvm::StringSwitch<std::pair<Group, Operation>>(source.text)
          .Case("+", {Arithmetic, Operation::Add})
          .Case("-", {Arithmetic, Operation::Subtract})
          .Case("*", {Arithmetic, Operation::Multiply})
          .Case("/", {Arithmetic, Operation::Divide})
          .Case("**", {Arithmetic, Operation::Power})
          .Case("=", {Comparison, Operation::Equal})
          .Case("^=", {Comparison, Operation::NotEqual})
          .Cases({"<", "^>="}, {Comparison, Operation::Less})
          .Cases({"<=", "^>"}, {Comparison, Operation::LessEqual})
          .Case(">", {Comparison, Operation::Greater})
          .Cases({">=", "^<"}, {Comparison, Operation::GreaterEqual})
          .Case("&", {Logical, Operation::And})
          .Case("|", {Logical, Operation::Or})
          .Default({Text, Operation::Concatenate});
  switch (group) {
  case Arithmetic:
    return arithmetic(operation, source.loc, std::move(left), std::move(right));
  case Comparison:
    return comparison(operation, source.loc, std::move(left), std::move(right));
  case Logical:
    return logical(operation, source.loc, std::move(left), std::move(right));
  case Text:
    return concatenation(source.loc, std::move(left), std::move(right));
  }
  llvm_unreachable("unknown operator");
}

typed::ExpressionPtr Analyzer::arithmetic(Operation operation, Loc loc,
                                          ExpressionPtr left,
                                          ExpressionPtr right) {
  left = toNumber(std::move(left));
  right = toNumber(std::move(right));
  if (!left || !right)
    return nullptr;
  if (operation == Operation::Power)
    return power(loc, std::move(left), std::move(right));

  Type leftType = left->type, rightType = right->type;
  convertOperands(leftType, rightType);
  Type type =
      operation == Operation::Multiply ? productType(leftType, rightType)
      : operation == Operation::Divide ? quotientType(leftType, rightType)
                                       : sumType(leftType, rightType);
  if (type.kind == Type::Float)
    leftType = rightType = type;
  return make(operation, type, loc, convert(std::move(left), leftType),
              convert(std::move(right), rightType));
}

typed::ExpressionPtr Analyzer::concatenation(Loc loc, ExpressionPtr left,
                                             ExpressionPtr right) {
  if (left->type.kind == Type::Bit && right->type.kind == Type::Bit)
    return error(loc, "bit strings longer than one bit are not supported yet");
  left = toCharacter(std::move(left));
  right = toCharacter(std::move(right));
  Type type = Type::character(left->type.length + right->type.length,
                              left->type.varying || right->type.varying);
  type.adjustable = left->type.adjustable || right->type.adjustable;
  // A || B || C is put together in one step.
  if (left->operation == Operation::Concatenate) {
    left->type = type;
    left->operands.push_back(std::move(right));
    return left;
  }
  return make(Operation::Concatenate, type, loc, std::move(left),
              std::move(right));
}

// Two strings are compared as such, everything else as numbers.
typed::ExpressionPtr Analyzer::comparison(Operation operation, Loc loc,
                                          ExpressionPtr left,
                                          ExpressionPtr right) {
  if (left->type.isArithmetic() || right->type.isArithmetic()) {
    left = toNumber(std::move(left));
    right = toNumber(std::move(right));
    if (!left || !right)
      return nullptr;
    Type leftType = left->type, rightType = right->type;
    convertOperands(leftType, rightType);
    if (leftType.kind == Type::Float)
      leftType = rightType = sumType(leftType, rightType);
    left = convert(std::move(left), leftType);
    right = convert(std::move(right), rightType);
  } else if (left->type.kind != right->type.kind) {
    left = toCharacter(std::move(left));
    right = toCharacter(std::move(right));
  }
  return make(operation, Type::bit(1), loc, std::move(left), std::move(right));
}

typed::ExpressionPtr Analyzer::logical(Operation operation, Loc loc,
                                       ExpressionPtr left,
                                       ExpressionPtr right) {
  if (left->type.kind != Type::Bit || right->type.kind != Type::Bit)
    return error(loc, "bit strings are not supported yet, so & and | need two "
                      "comparisons");
  return make(operation, Type::bit(1), loc, std::move(left), std::move(right));
}

// A condition is true if any bit of its value is 1. A number is converted to
// bits without its sign and fraction, so it is true from 1 or -1 on.
typed::ExpressionPtr Analyzer::condition(const syntax::Expression &source) {
  ExpressionPtr value = expression(source);
  if (!value || value->type.kind == Type::Bit)
    return value;
  value = toNumber(std::move(value));
  if (!value)
    return nullptr;
  Loc loc = value->loc;
  ExpressionPtr zero = make(Operation::Constant, Type::fixed(true, 31), loc);
  return make(Operation::NotEqual, Type::bit(1), loc,
              convert(std::move(value), Type::fixed(true, 31)),
              std::move(zero));
}

// Figure F-14 of the manual.
typed::ExpressionPtr Analyzer::power(Loc loc, ExpressionPtr left,
                                     ExpressionPtr right) {
  Type base = left->type, exponent = right->type;
  // A FIXED value and an unsigned constant, if the result is not too long.
  if (base.kind == Type::Fixed && exponent.isInteger() &&
      right->operation == Operation::Constant && right->integer > 0) {
    int most = maxPrecision(Type::Fixed, base.binary);
    int64_t count = right->integer;
    if (count <= most && (base.precision + 1) * count - 1 <= most) {
      Type type = Type::fixed(base.binary, (base.precision + 1) * count - 1,
                              base.scale * count);
      return make(Operation::PowerFixed, type, loc, std::move(left),
                  std::move(right));
    }
  }

  bool whole = exponent.isInteger();
  Type type = converted(base, Type::Float, base.binary);
  if (!whole || base.kind == Type::Fixed) {
    bool binary = base.binary || exponent.binary;
    type = sumType(converted(base, Type::Float, binary),
                   converted(exponent, Type::Float, binary));
  }
  return make(whole ? Operation::PowerInteger : Operation::Power, type, loc,
              convert(std::move(left), type),
              convert(std::move(right), whole ? Type::fixed(true, 31) : type));
}
