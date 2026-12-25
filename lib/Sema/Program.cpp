#include "Sema/Program.h"

#include "llvm/Support/Format.h"

using namespace plang;
using namespace plang::typed;

static const char *operationName(Expression::Operation operation) {
  switch (operation) {
  case Expression::Constant:
  case Expression::Load:
    break;
  case Expression::Convert:
    return "convert";
  case Expression::Negate:
    return "negate";
  case Expression::Add:
    return "add";
  case Expression::Subtract:
    return "subtract";
  case Expression::Multiply:
    return "multiply";
  case Expression::Divide:
    return "divide";
  case Expression::PowerFixed:
  case Expression::PowerInteger:
  case Expression::Power:
    return "power";
  case Expression::Absolute:
    return "abs";
  case Expression::Sign:
    return "sign";
  case Expression::Mod:
    return "mod";
  case Expression::Minimum:
    return "min";
  case Expression::Maximum:
    return "max";
  }
  return "";
}

namespace {
struct Dumper {
  const Program &program;
  llvm::raw_ostream &out;

  void operator()(const Assign &assign) {
    out << "  assign " << assign.target->name << " = ";
    line(*assign.value);
  }

  void operator()(const Display &display) {
    out << "  display ";
    line(*display.message);
  }

  void operator()(const PutSkip &put) {
    out << "  put " << program.files[put.file].name << " skip ";
    line(*put.lines);
  }

  void operator()(const PutList &put) {
    out << "  put " << program.files[put.file].name << " list ";
    line(*put.value);
  }

  void line(const Expression &value) {
    expression(value);
    out << '\n';
  }

  // Constants and operations are written with their type, such as
  // add fixed bin(16) (I, fixed bin(5) 1).
  void expression(const Expression &value) {
    if (value.operation == Expression::Load) {
      out << value.variable->name;
      return;
    }
    if (value.operation == Expression::Constant) {
      out << value.type.text() << ' ';
      if (value.type.kind == Type::Character)
        out << '\'' << value.text << '\'';
      else if (value.type.kind == Type::Float)
        out << llvm::format("%.16g", value.real);
      else
        fixed(value);
      return;
    }
    out << operationName(value.operation) << ' ' << value.type.text();
    const char *separator = " (";
    for (const ExpressionPtr &operand : value.operands) {
      out << separator;
      expression(*operand);
      separator = ", ";
    }
    out << ')';
  }

  // A constant with a point is written as its digits and the scale: 25/10**1.
  void fixed(const Expression &value) {
    out << value.integer;
    if (value.type.scale)
      out << (value.type.binary ? "/2**" : "/10**") << value.type.scale;
  }
};
} // namespace

void typed::dump(const Program &program, llvm::raw_ostream &out) {
  out << "program " << program.name << '\n';
  for (const File &file : program.files)
    out << "  file " << file.name << " print dd " << file.ddname << '\n';
  for (const auto &variable : program.variables)
    out << "  variable " << variable->name << ' ' << variable->type.text()
        << '\n';
  for (const Statement &statement : program.body)
    std::visit(Dumper{program, out}, statement);
}
