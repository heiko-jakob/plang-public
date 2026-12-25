#include "Sema/Program.h"

using namespace plang;
using namespace plang::typed;

namespace {
struct Dumper {
  llvm::raw_ostream &out;

  void operator()(const Display &display) {
    out << "  display ";
    character(display.text);
  }

  void character(const std::string &text) {
    out << "char(" << text.size() << ") '" << text << "'\n";
  }
};
} // namespace

void typed::dump(const Program &program, llvm::raw_ostream &out) {
  out << "program " << program.name << '\n';
  for (const Action &action : program.actions)
    std::visit(Dumper{out}, action);
}
