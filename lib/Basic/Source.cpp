#include "Basic/Source.h"

#include <algorithm>

using namespace plang;

Source::Source(std::string name, std::string text)
    : fileName(std::move(name)), content(std::move(text)), lineStarts{0} {
  for (Loc i = 0; i < content.size(); ++i)
    if (content[i] == '\n')
      lineStarts.push_back(i + 1);
}

LineColumn Source::position(Loc loc) const {
  auto next = std::upper_bound(lineStarts.begin(), lineStarts.end(), loc);
  unsigned line = next - lineStarts.begin();
  return {line, loc - lineStarts[line - 1] + 1};
}

llvm::StringRef Source::line(unsigned number) const {
  llvm::StringRef rest = text().substr(lineStarts[number - 1]);
  return rest.take_until([](char c) { return c == '\n' || c == '\r'; });
}
