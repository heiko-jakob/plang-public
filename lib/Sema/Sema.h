// Checks the syntax tree and builds the typed tree.
#pragma once

#include "Basic/Diagnostics.h"
#include "Sema/Program.h"
#include "Syntax/Tree.h"

namespace plang {

// The result is usable only if no errors were reported.
typed::Program analyze(const syntax::Procedure &procedure,
                       Diagnostics &diagnostics);

} // namespace plang
