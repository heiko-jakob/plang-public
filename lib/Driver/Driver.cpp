#include "Driver/Driver.h"

#include "Basic/Diagnostics.h"
#include "CodeGen/CodeGen.h"
#include "Driver/Linker.h"
#include "Sema/Sema.h"
#include "Syntax/Include.h"
#include "Syntax/Parser.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/FileUtilities.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/ToolOutputFile.h"
#include "llvm/Support/WithColor.h"
#include "llvm/TargetParser/Host.h"

using namespace plang;
using namespace llvm;

static Error fileError(const Twine &what, StringRef path,
                       std::error_code code) {
  return createStringError(what + " '" + path + "': " + code.message());
}

// Returns the target in the form used for directories, such as
// aarch64-linux-gnu.
static Expected<Triple> chooseTarget(StringRef name) {
  Triple given(name.empty() ? sys::getDefaultTargetTriple()
                            : Triple::normalize(name));
  bool known = given.getArch() == Triple::x86_64 ||
               given.getArch() == Triple::aarch64 ||
               given.getArch() == Triple::riscv64 ||
               given.getArch() == Triple::ppc64le || given.isSystemZ();
  if (!known || !given.isOSLinux() ||
      (given.getEnvironment() != Triple::GNU &&
       given.getEnvironment() != Triple::UnknownEnvironment))
    return createStringError("the target '" + given.str() +
                             "' is not supported; use x86_64-linux-gnu, "
                             "aarch64-linux-gnu, powerpc64le-linux-gnu, "
                             "riscv64-linux-gnu or s390x-linux-gnu");
  return Triple(Triple::getArchTypeName(given.getArch()) == "systemz"
                    ? "s390x-linux-gnu"
                    : Triple::getArchTypeName(given.getArch()) + "-linux-gnu");
}

static std::string outputPath(const Options &options) {
  if (!options.output.empty())
    return options.output;
  switch (options.kind) {
  case Output::Program:
    return sys::path::stem(options.input).str();
  case Output::Object:
    return (sys::path::stem(options.input) + ".o").str();
  case Output::LLVM:
    return (sys::path::stem(options.input) + ".ll").str();
  case Output::Syntax:
  case Output::Typed:
    return "-";
  }
  llvm_unreachable("unknown kind of output");
}

// Writes a file, or standard output for "-". An incomplete file is removed.
static Error write(StringRef path,
                   function_ref<Error(raw_pwrite_stream &)> content) {
  std::error_code code;
  ToolOutputFile file(path, code, sys::fs::OF_None);
  if (code)
    return fileError("cannot write", path, code);
  if (Error error = content(file.os()))
    return error;
  file.os().flush();
  if (file.os().has_error()) {
    code = file.os().error();
    file.os().clear_error();
    return fileError("cannot write", path, code);
  }
  file.keep();
  return Error::success();
}

static Error run(const Options &options) {
  Expected<Triple> triple = chooseTarget(options.target);
  if (!triple)
    return triple.takeError();

  auto buffer = MemoryBuffer::getFileOrSTDIN(options.input, /*IsText=*/true);
  if (!buffer)
    return fileError("cannot read", options.input, buffer.getError());

  Source source(options.input, (*buffer)->getBuffer().str());
  Diagnostics diagnostics(source, errs());
  // Errors in the source are already reported, so only the exit code is left.
  auto failed = [] { return createStringError(""); };

  // After an unclosed quote or comment, the parser would only find more errors
  // with the same cause.
  std::vector<Token> tokens =
      tokenizeAll(source, options.includeFolders, diagnostics);
  if (diagnostics.hasErrors())
    return failed();

  std::string output = outputPath(options);
  for (const auto &file : source.all())
    if (output != "-" && sys::fs::equivalent(output, file->name()))
      return createStringError("the output would replace the source file '" +
                               file->name() + "'; choose a name with -o");

  auto procedure = parse(tokens, diagnostics);
  if (!procedure || diagnostics.hasErrors())
    return failed();
  if (options.kind == Output::Syntax)
    return write(output, [&](raw_ostream &out) {
      syntax::dump(*procedure, source, out);
      return Error::success();
    });

  typed::Program program = analyze(*procedure, diagnostics);
  if (diagnostics.hasErrors())
    return failed();
  if (options.kind == Output::Typed)
    return write(output, [&](raw_ostream &out) {
      typed::dump(program, out);
      return Error::success();
    });

  auto machine = createTargetMachine(*triple);
  if (!machine)
    return machine.takeError();
  LLVMContext context;
  auto module = generate(program, source, **machine, context);
  if (options.kind == Output::LLVM)
    return write(output, [&](raw_ostream &out) {
      module->print(out, nullptr);
      return Error::success();
    });

  auto emit = [&](raw_pwrite_stream &out) {
    return emitObject(*module, **machine, out);
  };
  if (options.kind == Output::Object)
    return write(output, emit);

  SmallString<128> object;
  if (auto code = sys::fs::createTemporaryFile("plang", "o", object))
    return fileError("cannot create", "a temporary file", code);
  FileRemover remover(object);
  if (Error error = write(object, emit))
    return error;
  return link(options, *triple, object, output);
}

int plang::compile(const Options &options) {
  Error error = run(options);
  if (!error)
    return 0;
  std::string message = toString(std::move(error));
  if (!message.empty())
    errs() << "plang: error: " << message << '\n';
  return 1;
}
