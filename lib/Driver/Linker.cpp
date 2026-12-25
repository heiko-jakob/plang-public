#include "Driver/Linker.h"

#include "llvm/ADT/SmallVector.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Program.h"

using namespace plang;
using namespace llvm;

Error plang::link(const Options &options, const Triple &triple,
                  StringRef object, StringRef output) {
  auto program = sys::findProgramByName(options.linker);
  if (!program)
    return createStringError("cannot find the program '" + options.linker +
                             "' for linking; choose another one with "
                             "--linker=PROGRAM, for example --linker=gcc");

  SmallString<256> library(options.runtimeDirectory);
  sys::path::append(library, triple.str(), "libplang.a");
  if (!sys::fs::exists(library))
    return createStringError("the runtime library for " + triple.str() +
                             " is missing: " + library.str());

  SmallVector<StringRef> arguments = {options.linker};
  // Clang links for every target. GCC has one program per target instead, and
  // does not know this option.
  std::string target = "--target=" + triple.str();
  if (sys::path::filename(options.linker).contains("clang"))
    arguments.push_back(target);
  arguments.append({object, library, "-lm", "-o", output});

  std::string problem;
  int code = sys::ExecuteAndWait(*program, arguments, std::nullopt, {}, 0, 0,
                                 &problem);
  if (code == 0)
    return Error::success();
  return createStringError("linking with '" + options.linker + "' failed" +
                           (problem.empty() ? "" : ": " + problem));
}
