// Splits the text of a file into tokens.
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
    Number,     // an arithmetic constant, such as 15, 2.5E-3 or 101B
    Symbol,     // punctuation or an operator, such as ; or ||
  };
  Kind kind;
  Loc begin, end;
  // Names and numbers are in upper case, character constants have no quotes,
  // and the "not" sign is always written ^.
  std::string text;

  bool is(char symbol) const {
    return kind == Symbol && text.size() == 1 && text[0] == symbol;
  }
  bool is(llvm::StringRef nameOrSymbol) const {
    return (kind == Identifier || kind == Symbol) && nameOrSymbol == text;
  }
};

// Returns all tokens. The last one is always End.
std::vector<Token> tokenize(const Source::File &file, Diagnostics &diagnostics);

} // namespace plang
