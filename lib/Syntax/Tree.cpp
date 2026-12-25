#include "Syntax/Tree.h"

using namespace plang;
using namespace plang::syntax;

namespace {
class Dumper {
public:
  Dumper(const Source &source, llvm::raw_ostream &out)
      : source(source), out(out) {}

  void operator()(const Assign &assign) {
    out << "  assign" << at(assign.loc) << '\n';
    for (const Expression &target : assign.targets)
      line("target", target);
    line("value", assign.value);
  }

  void operator()(const Declare &declare) {
    out << "  declare" << at(declare.loc) << '\n';
    for (const Declare::Item &item : declare.items) {
      out << "    " << item.name.text << at(item.name.loc);
      for (const Declare::Attribute &attribute : item.attributes) {
        out << ' ' << attribute.name.text;
        arguments(attribute.arguments);
      }
      out << '\n';
    }
  }

  void operator()(const Display &display) {
    out << "  display" << at(display.loc) << '\n';
    line("value", display.message);
  }

  void operator()(const Put &put) {
    out << "  put" << at(put.loc) << '\n';
    if (put.file)
      out << "    file " << put.file->text << at(put.file->loc) << '\n';
    if (put.lines)
      line("skip", *put.lines);
    else if (put.skip)
      out << "    skip\n";
    for (const Expression &item : put.items)
      line("item", item);
  }

  std::string at(Loc loc) const {
    LineColumn position = source.position(loc);
    return " <" + std::to_string(position.line) + ":" +
           std::to_string(position.column) + ">";
  }

private:
  void line(const char *what, const Expression &value) {
    out << "    " << what << ' ';
    expression(value);
    out << at(value.loc) << '\n';
  }

  // Every operation is in parentheses, to show which one comes first.
  void expression(const Expression &value) {
    switch (value.kind) {
    case Expression::String:
      out << '\'' << value.text << '\'';
      break;
    case Expression::Number:
      out << value.text;
      break;
    case Expression::Reference:
      out << value.text;
      arguments(value.operands);
      break;
    case Expression::Prefix:
      out << '(' << value.text;
      expression(value.operands[0]);
      out << ')';
      break;
    case Expression::Infix:
      out << '(';
      expression(value.operands[0]);
      out << ' ' << value.text << ' ';
      expression(value.operands[1]);
      out << ')';
      break;
    }
  }

  void arguments(const std::vector<Expression> &values) {
    if (values.empty())
      return;
    const char *separator = "(";
    for (const Expression &value : values) {
      out << separator;
      expression(value);
      separator = ", ";
    }
    out << ')';
  }

  const Source &source;
  llvm::raw_ostream &out;
};
} // namespace

void syntax::dump(const Procedure &procedure, const Source &source,
                  llvm::raw_ostream &out) {
  Dumper dumper(source, out);
  out << "procedure " << procedure.name.text << dumper.at(procedure.name.loc)
      << '\n';
  for (const Statement &statement : procedure.body)
    std::visit(dumper, statement);
}
