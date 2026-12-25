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
  Lexer(const Source::File &file, Diagnostics &diagnostics)
      : text(file.text()), first(file.begin()), diagnostics(diagnostics) {}

  std::vector<Token> run();

private:
  char at(size_t i) const { return i < text.size() ? text[i] : '\0'; }
  void add(Token::Kind kind, size_t begin, std::string value) {
    tokens.push_back(
        {kind, Loc(first + begin), Loc(first + pos), std::move(value)});
  }
  void error(size_t begin, const llvm::Twine &message) {
    diagnostics.error(first + begin, message);
  }
  void comment();
  void string();
  void number();
  size_t notSign() const;
  bool symbol();

  StringRef text;
  Loc first; // the position of the text
  Diagnostics &diagnostics;
  size_t pos = 0;
  std::vector<Token> tokens;
};
} // namespace

void Lexer::comment() {
  size_t end = text.find("*/", pos + 2);
  if (end == StringRef::npos) {
    error(pos, "this comment is not closed with */");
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
      error(begin, "this constant is not closed with a quote on "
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

// Digits with an optional point, then optionally E and an exponent, then
// optionally B for a binary constant.
void Lexer::number() {
  size_t begin = pos;
  auto digits = [this] {
    while (llvm::isDigit(at(pos)))
      ++pos;
  };
  digits();
  if (at(pos) == '.') {
    ++pos;
    digits();
  }
  if (llvm::toUpper(at(pos)) == 'E') {
    size_t sign = at(pos + 1) == '+' || at(pos + 1) == '-';
    if (llvm::isDigit(at(pos + 1 + sign))) {
      pos += 1 + sign;
      digits();
    }
  }
  if (llvm::toUpper(at(pos)) == 'B')
    ++pos;
  if (isNameCharacter(at(pos))) {
    bool complex = llvm::toUpper(at(pos)) == 'I' && !isNameCharacter(at(pos + 1));
    error(pos, complex ? "complex numbers are not supported yet"
                                   : "a number cannot be followed directly by a "
                                     "letter");
    while (isNameCharacter(at(pos)))
      ++pos;
  }
  add(Token::Number, begin, text.slice(begin, pos).upper());
}

// The length of a "not" sign at the current position, or 0. PL/I uses the sign
// U+00AC, which is two bytes in UTF-8. ^ and ~ are the usual replacements.
size_t Lexer::notSign() const {
  if (at(pos) == '^' || at(pos) == '~')
    return 1;
  return text.substr(pos).starts_with("\xC2\xAC") ? 2 : 0;
}

bool Lexer::symbol() {
  size_t begin = pos;
  std::string value;
  if (size_t length = notSign()) {
    pos += length;
    value = "^";
    if (StringRef("=<>").contains(at(pos)) && pos < text.size())
      value += text[pos++];
  } else {
    for (StringRef two : {"**", "||", ">=", "<=", "->"})
      if (text.substr(pos).starts_with(two))
        value = two.str();
    if (value.empty() && StringRef("();:,.=+-*/&|<>%").contains(at(pos)))
      value = at(pos);
    pos += value.size();
  }
  if (value.empty())
    return false;
  add(Token::Symbol, begin, std::move(value));
  return true;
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
        error(begin, "this name is longer than 31 characters");
      add(Token::Identifier, begin, text.slice(begin, pos).upper());
    } else if (llvm::isDigit(c) || (c == '.' && llvm::isDigit(at(pos + 1)))) {
      number();
    } else if (!symbol()) {
      // Take a character outside ASCII as a whole, not byte by byte.
      do
        ++pos;
      while ((at(pos) & 0xC0) == 0x80);
      error(begin, "this character has no meaning in PL/I");
    }
  }
  add(Token::End, pos, "");
  return std::move(tokens);
}

std::vector<Token> plang::tokenize(const Source::File &file,
                                   Diagnostics &diagnostics) {
  return Lexer(file, diagnostics).run();
}
