#include "Sema/Sema.h"

#include "llvm/ADT/STLExtras.h"
#include <set>

using namespace plang;

namespace {
class Analyzer {
public:
  Analyzer(typed::Program &program, Diagnostics &diagnostics)
      : program(program), diagnostics(diagnostics) {}

  // Declarations are collected before anything else, because PL/I allows a
  // declaration after the first use of its name.
  void declare(const syntax::Declare &declare) {
    for (const syntax::Declare::Item &item : declare.items) {
      const std::string &name = item.name.text;
      if (!declared.insert(name).second)
        diagnostics.error(item.name.loc, name + " is declared twice");
      if (item.attributes.empty())
        diagnostics.error(item.name.loc,
                          "only files can be declared so far, with the "
                          "attributes FILE STREAM OUTPUT PRINT");
      else if (name != "SYSPRINT" && // always has PRINT
               llvm::none_of(item.attributes, [](const syntax::Name &attribute) {
                 return attribute.text == "PRINT";
               }))
        diagnostics.error(item.name.loc,
                          "files without the attribute PRINT are not supported "
                          "yet");
    }
  }

  void operator()(const syntax::Declare &) {}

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
  // Returns the index in Program::files. A file is added at its first use, so
  // files that are only declared are never created.
  std::optional<unsigned> findFile(const syntax::Put &put) {
    // Without FILE, PUT writes to SYSPRINT, which needs no declaration.
    std::string name = put.file ? put.file->text : "SYSPRINT";
    if (name != "SYSPRINT" && !declared.count(name)) {
      diagnostics.error(put.file->loc,
                        "the file " + name + " is not declared; add DECLARE " +
                            name + " FILE STREAM OUTPUT PRINT;");
      return std::nullopt;
    }
    // MVS knows a file by the first 8 characters of its name (manual C28-8201,
    // "Associating Data Sets with Files").
    std::string ddname = name.substr(0, 8);
    for (unsigned i = 0; i < program.files.size(); ++i) {
      if (program.files[i].name == name)
        return i;
      if (program.files[i].ddname == ddname)
        diagnostics.warning(put.file->loc,
                            "the files " + program.files[i].name + " and " +
                                name + " are both known as " + ddname +
                                ", so they overwrite each other");
    }
    program.files.push_back({name, ddname});
    return program.files.size() - 1;
  }

  std::set<std::string> declared;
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
    if (const auto *declare = std::get_if<syntax::Declare>(&statement))
      analyzer.declare(*declare);
  for (const syntax::Statement &statement : procedure.body)
    std::visit(analyzer, statement);
  return program;
}
