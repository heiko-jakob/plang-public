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

private:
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
