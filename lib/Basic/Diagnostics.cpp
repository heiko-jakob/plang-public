#include "Basic/Diagnostics.h"

using namespace plang;

void Diagnostics::error(Loc loc, const llvm::Twine &message) {
  ++errors;
  report(loc, "error", message);
}

void Diagnostics::warning(Loc loc, const llvm::Twine &message) {
  report(loc, "warning", message);
}

void Diagnostics::report(Loc loc, const char *kind,
                         const llvm::Twine &message) {
  LineColumn at = source.position(loc);
  llvm::StringRef line = source.line(loc);
  out << source.file(loc).name() << ':' << at.line << ':' << at.column << ": " << kind
      << ": " << message << '\n'
      << line << '\n';
  // Repeat tabs, so that the marker stands below the right character.
  for (char c : line.take_front(at.column - 1))
    out << (c == '\t' ? '\t' : ' ');
  out << "^\n";
}
