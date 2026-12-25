// Splits the source text into tokens.
#pragma once

#include "Basic/Diagnostics.h"
#include <string>
#include <vector>

namespace plang {

struct Token {
  enum Kind {
    End,        // end of the file
    Identifier, // a name or a keyword: PL/I has no reserved words
    String,     // a character constant
    Number,
    Symbol, // one character, such as ; or (
  };
  Kind kind;
  Loc begin, end;
  std::string text; // names in upper case, constants without their quotes

  bool is(char symbol) const { return kind == Symbol && text[0] == symbol; }
  bool is(llvm::StringRef name) const {
    return kind == Identifier && name == text;
  }
};

// Returns all tokens. The last one is always End.
std::vector<Token> tokenize(const Source &source, Diagnostics &diagnostics);

} // namespace plang
