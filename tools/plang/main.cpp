// The plang command.
#include "Driver/Driver.h"

#include "llvm/Support/CommandLine.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/InitLLVM.h"
#include "llvm/Support/Path.h"

using namespace llvm;
using plang::Output;

static cl::OptionCategory category("Options of plang");

static cl::opt<std::string> input(cl::Positional, cl::Required,
                                  cl::desc("SOURCE"), cl::cat(category));
static cl::opt<std::string> output("o", cl::value_desc("file"),
                                   cl::desc("Where to write the result"),
                                   cl::cat(category));
static cl::opt<Output>
    kind(cl::desc("What to create, instead of a program:"),
         cl::values(clEnumValN(Output::Object, "c", "An object file"),
                    clEnumValN(Output::LLVM, "emit-llvm", "LLVM IR as text"),
                    clEnumValN(Output::Syntax, "dump-ast", "The syntax tree"),
                    clEnumValN(Output::Typed, "dump-typed", "The typed tree")),
         cl::init(Output::Program), cl::cat(category));
static cl::opt<std::string>
    target("target", cl::value_desc("target"),
           cl::desc("x86_64-linux-gnu, aarch64-linux-gnu, riscv64-linux-gnu or "
                    "s390x-linux-gnu; "
                    "the default is this machine"),
           cl::cat(category));
static cl::list<std::string>
    includeFolders("I", cl::Prefix, cl::value_desc("folder"),
                   cl::desc("Where to look for the texts of %INCLUDE"),
                   cl::cat(category));
static cl::opt<std::string>
    linker("linker", cl::value_desc("program"), cl::init("clang"),
           cl::desc("The C compiler to link with, such as gcc or "
                    "s390x-linux-gnu-gcc; the default is clang"),
           cl::cat(category));

int main(int argc, char **argv) {
  InitLLVM setup(argc, argv);
  cl::HideUnrelatedOptions(category);
  cl::SetVersionPrinter([](raw_ostream &out) {
    out << "plang " PLANG_VERSION ", LLVM " LLVM_VERSION_STRING "\n";
  });
  cl::ParseCommandLineOptions(argc, argv, "Plang, a PL/I compiler\n");

  // The runtime library is next to the compiler: bin/plang, lib/plang/.
  static int here;
  SmallString<256> runtime(sys::path::parent_path(
      sys::path::parent_path(sys::fs::getMainExecutable(argv[0], &here))));
  sys::path::append(runtime, "lib", "plang");

  plang::Options options;
  options.input = input;
  options.output = output;
  options.kind = kind;
  options.target = target;
  options.linker = linker;
  options.includeFolders = includeFolders;
  options.runtimeDirectory = runtime.str().str();
  return plang::compile(options);
}
