#include "Basic/Source.h"

#include "llvm/ADT/STLExtras.h"

using namespace plang;

Source::File::File(std::string name, std::string text, Loc begin)
    : fileName(std::move(name)), content(std::move(text)), first(begin),
      lineStarts{0} {
  for (Loc i = 0; i < content.size(); ++i)
    if (content[i] == '\n')
      lineStarts.push_back(i + 1);
}

const Source::File &Source::add(std::string name, std::string text) {
  // The end of a file is a position too.
  Loc begin = files.empty()
                  ? 0
                  : files.back()->first + files.back()->content.size() + 1;
  files.push_back(
      std::make_unique<File>(std::move(name), std::move(text), begin));
  return *files.back();
}

const Source::File &Source::file(Loc loc) const {
  auto next = llvm::partition_point(
      files, [&](const auto &file) { return file->first <= loc; });
  return **std::prev(next);
}

LineColumn Source::position(Loc loc) const {
  const File &file = this->file(loc);
  Loc offset = loc - file.first;
  auto next = llvm::upper_bound(file.lineStarts, offset);
  return {unsigned(next - file.lineStarts.begin()),
          offset - *std::prev(next) + 1};
}

llvm::StringRef Source::line(Loc loc) const {
  const File &file = this->file(loc);
  llvm::StringRef rest =
      file.text().substr(file.lineStarts[position(loc).line - 1]);
  return rest.take_until([](char c) { return c == '\n' || c == '\r'; });
}
