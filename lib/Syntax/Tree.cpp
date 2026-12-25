#include "Syntax/Tree.h"

using namespace plang;
using namespace plang::syntax;

namespace {
class Dumper {
public:
  Dumper(const Source &source, llvm::raw_ostream &out)
      : source(source), out(out) {}

  // Each statement is one line, followed by its parts and inner statements,
  // which are indented further.
  void body(const Body &statements) {
    ++depth;
    for (const Statement &statement : statements) {
      for (const Name &label : statement.labels)
        begin("label ") << label.text << at(label.loc) << '\n';
      loc = statement.loc;
      std::visit(*this, statement.content);
    }
    --depth;
  }

  void operator()(const Assign &assign) {
    title("assign");
    for (const Expression &target : assign.targets)
      part("target", target);
    part("value", assign.value);
  }

  void operator()(const Declare &declare) {
    title("declare");
    for (const Declare::Item &item : declare.items) {
      begin("  ") << item.name.text << at(item.name.loc);
      for (const Declare::Attribute &attribute : item.attributes) {
        out << ' ';
        this->attribute(attribute);
      }
      out << '\n';
    }
  }

  void operator()(const Begin &block) {
    title("begin");
    body(block.body);
  }

  void operator()(const Call &call) {
    title("call");
    part("procedure", call.procedure);
  }

  void operator()(const Procedure &procedure) {
    begin("procedure ") << procedure.name.text;
    const char *separator = "(";
    for (const Name &parameter : procedure.parameters) {
      out << separator << parameter.text;
      separator = ", ";
    }
    if (!procedure.parameters.empty())
      out << ')';
    if (procedure.returns) {
      out << ' ';
      attribute(*procedure.returns);
    }
    out << at(procedure.name.loc) << '\n';
    body(procedure.body);
  }

  void operator()(const Display &display) {
    title("display");
    part("value", display.message);
  }

  void operator()(const Empty &) { title("empty"); }

  void operator()(const GoTo &jump) {
    begin("go to ") << jump.label.text << at(loc) << '\n';
  }

  void operator()(const Group &group) {
    title("do");
    if (group.condition)
      part("while", *group.condition);
    if (group.variable)
      part("variable", *group.variable);
    for (const Group::Specification &specification : group.specifications) {
      part("from", specification.from);
      if (specification.to)
        part("to", *specification.to);
      if (specification.by)
        part("by", *specification.by);
      if (specification.condition)
        part("while", *specification.condition);
    }
    body(group.body);
  }

  void operator()(const If &branch) {
    title("if");
    part("condition", branch.condition);
    body(branch.thenBody);
    if (!branch.elseBody.empty()) {
      begin("else\n");
      body(branch.elseBody);
    }
  }

  void operator()(const Put &put) {
    title("put");
    if (put.file)
      begin("  file ") << put.file->text << at(put.file->loc) << '\n';
    if (put.lines)
      part("skip", *put.lines);
    else if (put.skip)
      begin("  skip\n");
    for (const Expression &item : put.items)
      part("item", item);
  }

  void operator()(const Return &result) {
    title("return");
    if (result.value)
      part("value", *result.value);
  }
  void operator()(const Stop &) { title("stop"); }

  std::string at(Loc loc) const {
    LineColumn position = source.position(loc);
    return " <" + std::to_string(position.line) + ":" +
           std::to_string(position.column) + ">";
  }

private:
  llvm::raw_ostream &begin(const char *text) {
    return out.indent(2 * depth) << text;
  }

  void title(const char *name) { begin(name) << at(loc) << '\n'; }

  void part(const char *what, const Expression &value) {
    begin("  ") << what << ' ';
    expression(value);
    out << at(value.loc) << '\n';
  }

  void attribute(const Declare::Attribute &attribute) {
    out << attribute.name.text;
    arguments(attribute.arguments);
    if (!attribute.hasTypes)
      return;
    out << '(';
    const char *separator = "";
    for (const auto &type : attribute.types) {
      out << separator;
      for (const Declare::Attribute &part : type) {
        this->attribute(part);
        if (&part != &type.back())
          out << ' ';
      }
      separator = ", ";
    }
    out << ')';
  }

  // Every operation is in parentheses, to show which one comes first.
  void expression(const Expression &value) {
    switch (value.kind) {
    case Expression::String:
      out << '\'' << value.text << '\'';
      break;
    case Expression::Bits:
      out << '\'' << value.text << "'B";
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
    case Expression::Asterisk:
      out << '*';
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
  unsigned depth = 0;
  Loc loc = 0; // of the current statement
};
} // namespace

void syntax::dump(const Procedure &procedure, const Source &source,
                  llvm::raw_ostream &out) {
  Dumper dumper(source, out);
  dumper(procedure);
}
