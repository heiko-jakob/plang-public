#include "Syntax/Lexer.h"

#include "llvm/ADT/StringExtras.h"

using namespace plang;
using llvm::StringRef;

// The letters of PL/I include $, # and @.
static bool isLetter(char c) {
  return llvm::isAlpha(c) || c == '$' || c == '#' || c == '@';
}

static bool isNameCharacter(char c) {
  return isLetter(c) || llvm::isDigit(c) || c == '_';
}

namespace {
class Lexer {
public:
  Lexer(const Source &source, Diagnostics &diagnostics)
      : text(source.text()), diagnostics(diagnostics) {}

  std::vector<Token> run();

private:
  char at(size_t i) const { return i < text.size() ? text[i] : '\0'; }
  void add(Token::Kind kind, size_t begin, std::string value) {
    tokens.push_back({kind, Loc(begin), Loc(pos), std::move(value)});
  }
  void comment();
  void string();

  StringRef text;
  Diagnostics &diagnostics;
  size_t pos = 0;
  std::vector<Token> tokens;
};
} // namespace

void Lexer::comment() {
  size_t end = text.find("*/", pos + 2);
  if (end == StringRef::npos) {
    diagnostics.error(pos, "this comment is not closed with */");
    pos = text.size();
  } else {
    pos = end + 2;
  }
}

void Lexer::string() {
  size_t begin = pos++;
  std::string value;
  while (true) {
    char c = at(pos);
    if (pos >= text.size() || c == '\n' || c == '\r') {
      diagnostics.error(begin, "this constant is not closed with a quote on "
                               "the same line");
      break;
    }
    ++pos;
    if (c == '\'') {
      if (at(pos) != '\'')
        break;
      ++pos; // two quotes stand for one
    }
    value += c;
  }
  add(Token::String, begin, std::move(value));
}

std::vector<Token> Lexer::run() {
  constexpr size_t maxName = 31;
  while (pos < text.size()) {
    char c = text[pos];
    size_t begin = pos;
    if (llvm::isSpace(c)) {
      ++pos;
    } else if (c == '/' && at(pos + 1) == '*') {
      comment();
    } else if (c == '\'') {
      string();
    } else if (isLetter(c)) {
      while (isNameCharacter(at(pos)))
        ++pos;
      if (pos - begin > maxName)
        diagnostics.error(begin, "this name is longer than 31 characters");
      add(Token::Identifier, begin, text.slice(begin, pos).upper());
    } else if (llvm::isDigit(c)) {
      while (llvm::isDigit(at(pos)))
        ++pos;
      add(Token::Number, begin, text.slice(begin, pos).str());
    } else if (StringRef("();:,.=+-*/&|<>%^~").contains(c)) {
      ++pos;
      add(Token::Symbol, begin, std::string(1, c));
    } else {
      // Take a character outside ASCII as a whole, not byte by byte.
      do
        ++pos;
      while ((at(pos) & 0xC0) == 0x80);
      diagnostics.error(begin, "this character has no meaning in PL/I");
    }
  }
  add(Token::End, pos, "");
  return std::move(tokens);
}

std::vector<Token> plang::tokenize(const Source &source,
                                   Diagnostics &diagnostics) {
  return Lexer(source, diagnostics).run();
}
