#include "Sema/Program.h"

using namespace plang;
using namespace plang::typed;

namespace {
struct Dumper {
  const Program &program;
  llvm::raw_ostream &out;

  void operator()(const Display &display) {
    out << "  display ";
    character(display.text);
  }

  void operator()(const PutSkip &put) {
    out << "  put " << program.files[put.file].name << " skip " << put.lines
        << '\n';
  }

  void operator()(const PutListCharacter &put) {
    out << "  put " << program.files[put.file].name << " list ";
    character(put.text);
  }

  void character(const std::string &text) {
    out << "char(" << text.size() << ") '" << text << "'\n";
  }
};
} // namespace

void typed::dump(const Program &program, llvm::raw_ostream &out) {
  out << "program " << program.name << '\n';
  for (const File &file : program.files)
    out << "  file " << file.name << " print dd " << file.ddname << '\n';
  for (const Action &action : program.actions)
    std::visit(Dumper{program, out}, action);
}
