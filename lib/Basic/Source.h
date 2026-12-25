// The source file being compiled, and positions in it.
#pragma once

#include "llvm/ADT/StringRef.h"
#include <cstdint>
#include <string>
#include <vector>

namespace plang {

// A position, as an offset into the source text.
using Loc = uint32_t;

struct LineColumn {
  unsigned line, column; // both start at 1
};

class Source {
public:
  Source(std::string name, std::string text);

  llvm::StringRef name() const { return fileName; }
  llvm::StringRef text() const { return content; }
  LineColumn position(Loc loc) const;
  llvm::StringRef line(unsigned number) const; // without the line end

private:
  std::string fileName, content;
  std::vector<Loc> lineStarts;
};

} // namespace plang
