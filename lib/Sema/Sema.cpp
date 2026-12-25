#include "Sema/Sema.h"

using namespace plang;

namespace {
class Analyzer {
public:
  Analyzer(typed::Program &program, Diagnostics &diagnostics)
      : program(program), diagnostics(diagnostics) {}

  void operator()(const syntax::Display &display) {
    // The limit of PL/I (F), manual C28-8201. The runtime applies it.
    if (display.message.text.size() > 126)
      diagnostics.warning(display.message.loc,
                          "DISPLAY shows only the first 126 characters");
    program.actions.push_back(typed::Display{display.message.text});
  }

  void operator()(const syntax::Put &put) {
    std::optional<unsigned> file = findFile(put);
    if (!file)
      return;
    // SKIP takes effect before the list, wherever it is written.
    if (put.skip)
      program.actions.push_back(typed::PutSkip{*file, *put.skip});
    for (const syntax::Constant &item : put.items)
      program.actions.push_back(typed::PutListCharacter{*file, item.text});
  }

private:
  // Without FILE, PUT writes to SYSPRINT, which needs no declaration.
  std::optional<unsigned> findFile(const syntax::Put &put) {
    std::string name = put.file ? put.file->text : "SYSPRINT";
    for (unsigned i = 0; i < program.files.size(); ++i)
      if (program.files[i].name == name)
        return i;
    if (name != "SYSPRINT") {
      diagnostics.error(put.file->loc, "the file " + name +
                                           " is not declared");
      return std::nullopt;
    }
    program.files.push_back({name});
    return program.files.size() - 1;
  }

  typed::Program &program;
  Diagnostics &diagnostics;
};
} // namespace

typed::Program plang::analyze(const syntax::Procedure &procedure,
                              Diagnostics &diagnostics) {
  typed::Program program;
  program.name = procedure.name.text;
  Analyzer analyzer(program, diagnostics);
  for (const syntax::Statement &statement : procedure.body)
    std::visit(analyzer, statement);
  return program;
}
