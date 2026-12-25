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
  case Expression::Equal:
    return "equal";
  case Expression::NotEqual:
    return "not equal";
  case Expression::Less:
    return "less";
  case Expression::LessEqual:
    return "less or equal";
  case Expression::Greater:
    return "greater";
  case Expression::GreaterEqual:
    return "greater or equal";
  case Expression::And:
    return "and";
  case Expression::Or:
    return "or";
  case Expression::Not:
    return "not";
  case Expression::Concatenate:
    return "concatenate";
  case Expression::Substring:
    return "substring";
  case Expression::Length:
    return "length";
  case Expression::Index:
    return "index";
  case Expression::Call:
    return "call";
  case Expression::Reference:
    return "reference";
  case Expression::Copy:
    return "copy";
  case Expression::EntryValue:
    return "entry";
  }
  return "";
}

namespace {
struct Dumper {
  const Program &program;
  llvm::raw_ostream &out;
  unsigned depth = 0;

  void body(const Body &statements) {
    ++depth;
    for (const Statement &statement : statements)
      std::visit(*this, statement.content);
    --depth;
  }

  llvm::raw_ostream &begin(const char *text) {
    return out.indent(2 * depth) << text;
  }

  void operator()(const Allocate &allocate) {
    begin("allocate ") << allocate.variable->name << '\n';
  }

  void operator()(const Begin &block) {
    begin("begin\n");
    body(block.block->setup);
    body(block.block->body);
  }

  void operator()(const CallStatement &statement) {
    begin("");
    line(*statement.call);
  }

  void operator()(const Assign &assign) {
    begin("assign ") << assign.target->name << " = ";
    line(*assign.value);
    if (assign.start) {
      begin("  start ");
      line(*assign.start);
    }
    if (assign.length) {
      begin("  length ");
      line(*assign.length);
    }
  }

  void operator()(const Display &display) {
    begin("display ");
    line(*display.message);
  }

  void operator()(const GoTo &jump) {
    begin("go to ") << jump.label->name << '\n';
  }

  void operator()(const If &branch) {
    begin("if ");
    line(*branch.condition);
    body(branch.thenBody);
    if (!branch.elseBody.empty()) {
      begin("else\n");
      body(branch.elseBody);
    }
  }

  void operator()(const Label *label) {
    begin("label ") << label->name << '\n';
  }

  void operator()(const Loop &loop) {
    for (const Loop::Specification &specification : loop.specifications) {
      if (!specification.start.empty()) {
        begin("start\n");
        body(specification.start);
      }
      begin(specification.repeats ? "while " : "once ");
      if (specification.condition)
        line(*specification.condition);
      else
        out << "always\n";
      if (!specification.next.empty()) {
        begin("next\n");
        body(specification.next);
      }
    }
    begin("do\n");
    body(loop.body);
  }

  void operator()(const PutSkip &put) {
    begin("put ") << program.files[put.file].name << " skip ";
    line(*put.lines);
  }

  void operator()(const PutList &put) {
    begin("put ") << program.files[put.file].name << " list ";
    line(*put.value);
  }

  void operator()(const Return &result) {
    if (!result.value) {
      begin("return\n");
      return;
    }
    begin("return ");
    line(*result.value);
  }
  void operator()(const Stop &) { begin("stop\n"); }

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
      else if (value.type.kind == Type::Bit)
        out << '\'' << value.integer << "'B";
      else
        fixed(value);
      return;
    }
    out << operationName(value.operation) << ' ';
    if (value.operation != Expression::EntryValue)
      out << value.type.text() << ' ';
    if (value.variable)
      out << value.variable->name;
    if (value.procedure)
      out << value.procedure->name;
    if (value.operation == Expression::Reference ||
        value.operation == Expression::EntryValue)
      return;
    const char *separator = "";
    if (value.variable || value.procedure)
      out << ' ';
    out << '(';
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
  Dumper dumper{program, out};
  dumper.body(program.setup);
  for (const auto &procedure : program.procedures) {
    if (procedure->outer) {
      out << "procedure " << procedure->name << " in " << procedure->outer->name
          << " returns " << procedure->entry.result.text() << '\n';
      for (const Variable *parameter : procedure->parameters)
        out << "  parameter " << parameter->name << ' '
            << parameter->type.text() << '\n';
    }
    for (const auto &variable : procedure->variables)
      if (variable->storage != Variable::Parameter)
        out << "  variable " << variable->name << ' ' << variable->type.text()
            << (variable->storage == Variable::Static ? " static" : "") << '\n';
    dumper.body(procedure->block->setup);
    dumper.body(procedure->block->body);
  }
}
