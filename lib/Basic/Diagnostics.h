// Error messages and warnings about the source file.
#pragma once

#include "Basic/Source.h"
#include "llvm/ADT/Twine.h"
#include "llvm/Support/raw_ostream.h"

namespace plang {

class Diagnostics {
public:
  Diagnostics(const Source &source, llvm::raw_ostream &out)
      : source(source), out(out) {}

  void error(Loc loc, const llvm::Twine &message);
  void warning(Loc loc, const llvm::Twine &message);
  bool hasErrors() const { return errors > 0; }

private:
  void report(Loc loc, const char *kind, const llvm::Twine &message);

  const Source &source;
  llvm::raw_ostream &out;
  unsigned errors = 0;
};

} // namespace plang
