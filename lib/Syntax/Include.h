// The preprocessor statement %INCLUDE. Its others are not supported yet.
#pragma once

#include "Syntax/Lexer.h"

namespace plang {

// Returns the tokens of the main file, with those of the included files in
// their places. %INCLUDE NAME; looks for a file next to the one it is in, next
// to the main file, and in the given folders. %INCLUDE LIBRARY(NAME); looks
// only in the folder that the variable DD_LIBRARY names, like a DD statement on
// MVS.
std::vector<Token> tokenizeAll(Source &source,
                               const std::vector<std::string> &folders,
                               Diagnostics &diagnostics);

} // namespace plang
