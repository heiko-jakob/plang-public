#include "Syntax/Include.h"

#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include <cstdlib>
#include <optional>

using namespace plang;
using llvm::StringRef;
namespace path = llvm::sys::path;

namespace {
class Includer {
public:
  Includer(Source &source, const std::vector<std::string> &folders,
           Diagnostics &diagnostics)
      : source(source), folders(folders), diagnostics(diagnostics) {}

  void file(const Source::File &file);
  std::vector<Token> result;

private:
  const Token *statement(const Token *token);
  bool item(const Token *&token);
  void include(const Token &name, const Token *library);
  std::optional<std::string> find(const Token &name, const Token *library);
  std::vector<std::string> foldersOf(StringRef library, Loc loc);

  Source &source;
  const std::vector<std::string> &folders;
  Diagnostics &diagnostics;
  std::vector<std::string> open; // the files around the current place
};
} // namespace

void Includer::file(const Source::File &file) {
  open.push_back(file.name().str());
  std::vector<Token> tokens = tokenize(file, diagnostics);
  const Token *token = tokens.data();
  while (token->kind != Token::End) {
    if (token->is('%') && token[1].is("INCLUDE"))
      token = statement(token + 2);
    else
      result.push_back(*token++);
  }
  open.pop_back();
  if (open.empty())
    result.push_back(*token);
}

// Reads what follows %INCLUDE and returns the token behind it.
const Token *Includer::statement(const Token *token) {
  bool valid = item(token);
  while (valid && token->is(',')) {
    ++token;
    valid = item(token);
  }
  if (valid && !token->is(';')) {
    diagnostics.error(token[-1].end, "expected ';' at the end of the %INCLUDE "
                                     "statement");
    return token;
  }
  while (token->kind != Token::End && !token->is(';'))
    ++token;
  return token->is(';') ? token + 1 : token;
}

// Reads NAME or LIBRARY(NAME). Returns false if it is neither.
bool Includer::item(const Token *&token) {
  auto fail = [&](Loc loc, const char *message) {
    diagnostics.error(loc, message);
    return false;
  };
  if (token->kind != Token::Identifier)
    return fail(token->begin, "expected the name of a text to include");
  if (!token[1].is('(')) {
    include(*token, nullptr);
    token += 1;
    return true;
  }
  if (token[2].kind != Token::Identifier || !token[3].is(')'))
    return fail(token[2].begin,
                "expected a name in parentheses, as in LIBRARY(NAME)");
  include(token[2], token);
  token += 4;
  return true;
}

void Includer::include(const Token &name, const Token *library) {
  std::optional<std::string> found = find(name, library);
  if (!found)
    return;
  if (llvm::any_of(open, [&](const std::string &outer) {
        return llvm::sys::fs::equivalent(outer, *found);
      })) {
    diagnostics.error(name.begin, "the file " + *found + " includes itself");
    return;
  }
  auto buffer = llvm::MemoryBuffer::getFile(*found, /*IsText=*/true);
  if (!buffer) {
    diagnostics.error(name.begin, "cannot read " + *found + ": " +
                                      buffer.getError().message());
    return;
  }
  file(source.add(*found, (*buffer)->getBuffer().str()));
}

// Without a library, SYSLIB is assumed, as on MVS.
std::vector<std::string> Includer::foldersOf(StringRef library, Loc loc) {
  std::vector<std::string> result;
  if (library == "SYSLIB") {
    result.push_back(path::parent_path(source.file(loc).name()).str());
    result.push_back(path::parent_path(source.main().name()).str());
    result.insert(result.end(), folders.begin(), folders.end());
  }
  if (const char *folder = std::getenv(("DD_" + library).str().c_str()))
    result.push_back(folder);
  return result;
}

std::optional<std::string> Includer::find(const Token &name,
                                          const Token *library) {
  StringRef libraryName = library ? StringRef(library->text) : "SYSLIB";
  std::vector<std::string> places = foldersOf(libraryName, name.begin);
  if (places.empty()) {
    diagnostics.error(library->begin,
                      "the variable DD_" + libraryName +
                          " has to name the folder of the library " +
                          libraryName);
    return std::nullopt;
  }
  const Source::File &here = source.file(name.begin);
  std::string written =
      here.text()
          .slice(name.begin - here.begin(), name.end - here.begin())
          .str();
  for (const std::string &folder : places)
    for (const char *extension : {".inc", ".pli"})
      for (const std::string &spelling :
           {written, name.text, StringRef(name.text).lower()}) {
        llvm::SmallString<128> file(folder);
        path::append(file, spelling + extension);
        if (llvm::sys::fs::is_regular_file(file))
          return file.str().str();
      }
  diagnostics.error(
      name.begin, "cannot find " + name.text + ".inc or " + name.text + ".pli" +
                      (library ? " in the library " + libraryName
                               : llvm::Twine("; -I adds a folder")));
  return std::nullopt;
}

std::vector<Token> plang::tokenizeAll(Source &source,
                                      const std::vector<std::string> &folders,
                                      Diagnostics &diagnostics) {
  Includer includer(source, folders, diagnostics);
  includer.file(source.main());
  return std::move(includer.result);
}
