// The source file being compiled with all files it includes, and positions in
// them.
#pragma once

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringRef.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace plang {

// A position in any of the files. The files are numbered through: each one
// begins where the one before it ends.
using Loc = uint32_t;

struct LineColumn {
  unsigned line, column; // both start at 1
};

class Source {
public:
  class File {
  public:
    File(std::string name, std::string text, Loc begin);

    llvm::StringRef name() const { return fileName; }
    llvm::StringRef text() const { return content; }
    Loc begin() const { return first; }

  private:
    friend Source;
    std::string fileName, content;
    Loc first;
    std::vector<Loc> lineStarts; // offsets in the text
  };

  // The main file
  Source(std::string name, std::string text) {
    add(std::move(name), std::move(text));
  }

  const File &add(std::string name, std::string text);
  const File &main() const { return *files[0]; }
  // The main file and all included ones.
  llvm::ArrayRef<std::unique_ptr<File>> all() const { return files; }
  const File &file(Loc loc) const;
  LineColumn position(Loc loc) const;  // in its file
  llvm::StringRef line(Loc loc) const; // the whole line, without its end

private:
  std::vector<std::unique_ptr<File>> files;
};

} // namespace plang
