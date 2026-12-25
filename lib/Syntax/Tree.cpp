#include "Syntax/Tree.h"

using namespace plang;
using namespace plang::syntax;

namespace {
class Dumper {
public:
  Dumper(const Source &source, llvm::raw_ostream &out)
      : source(source), out(out) {}

  void operator()(const Declare &declare) {
    out << "  declare" << at(declare.loc) << '\n';
    for (const Declare::Item &item : declare.items) {
      out << "    " << item.name.text << at(item.name.loc);
      for (const Name &attribute : item.attributes)
        out << ' ' << attribute.text;
      out << '\n';
    }
  }

  void operator()(const Display &display) {
    out << "  display" << at(display.loc) << '\n';
    constant(display.message);
  }

  void operator()(const Put &put) {
    out << "  put" << at(put.loc) << '\n';
    if (put.file)
      out << "    file " << put.file->text << at(put.file->loc) << '\n';
    if (put.skip)
      out << "    skip " << *put.skip << '\n';
    for (const Constant &item : put.items)
      constant(item);
  }

  void constant(const Constant &constant) {
    out << "    constant '" << constant.text << "'" << at(constant.loc) << '\n';
  }

  std::string at(Loc loc) const {
    LineColumn position = source.position(loc);
    return " <" + std::to_string(position.line) + ":" +
           std::to_string(position.column) + ">";
  }

private:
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
