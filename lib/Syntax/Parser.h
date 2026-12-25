// Builds the syntax tree from the tokens.
#pragma once

#include "Syntax/Lexer.h"
#include "Syntax/Tree.h"
#include <optional>

namespace plang {

// Parses the one procedure of a source file. After an error it goes on with the
// next statement, so one run can report several errors. The result is usable
// only if there were none.
std::optional<syntax::Procedure> parse(const std::vector<Token> &tokens,
                                       Diagnostics &diagnostics);

} // namespace plang
