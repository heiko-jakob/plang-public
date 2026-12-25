#include "CodeGen/CodeGen.h"

#include "CodeGen/Generator.h"
#include "llvm/IR/LegacyPassManager.h"
#include "llvm/IR/Verifier.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/TargetSelect.h"

using namespace plang;
using namespace llvm;

Expected<std::unique_ptr<TargetMachine>>
plang::createTargetMachine(const Triple &triple) {
  InitializeAllTargetInfos();
  InitializeAllTargets();
  InitializeAllTargetMCs();
  InitializeAllAsmPrinters();

  std::string problem;
  const Target *target = TargetRegistry::lookupTarget(triple, problem);
  if (!target)
    return createStringError(problem);
  // The oldest processor each target supports, as in cmake/toolchains.
  StringRef processor = "generic", features;
  TargetOptions options;
  if (triple.isSystemZ()) {
    processor = "z196";
  } else if (triple.getArch() == Triple::x86_64) {
    processor = "x86-64";
  } else if (triple.isPPC64()) {
    processor = "ppc64le"; // POWER8
  } else if (triple.isRISCV64()) {
    // RV64GC with its usual calling convention, as Linux distributions use it.
    // LLVM's own default has no floating-point registers.
    processor = "generic-rv64";
    features = "+m,+a,+f,+d,+c";
    options.MCOptions.ABIName = "lp64d";
  }
  return std::unique_ptr<TargetMachine>(target->createTargetMachine(
      triple, processor, features, options, Reloc::PIC_));
}

std::unique_ptr<Module> plang::generate(const typed::Program &program,
                                        const Source &source,
                                        const TargetMachine &machine,
                                        LLVMContext &context) {
  auto module = std::make_unique<Module>(source.main().name(), context);
  module->setTargetTriple(machine.getTargetTriple());
  module->setDataLayout(machine.createDataLayout());
  // Linux distributions link programs as position-independent by default.
  module->setPICLevel(PICLevel::BigPIC);
  module->setPIELevel(PIELevel::Large);
  Generator(*module, source).run(program);
  return module;
}

Error plang::emitObject(Module &module, TargetMachine &machine,
                        raw_pwrite_stream &out) {
  std::string problem;
  raw_string_ostream problemStream(problem);
  if (verifyModule(module, &problemStream))
    return createStringError("internal error, invalid LLVM IR: " + problem);
  legacy::PassManager passes;
  if (machine.addPassesToEmitFile(passes, out, nullptr,
                                  CodeGenFileType::ObjectFile))
    return createStringError("this target cannot create object files");
  passes.run(module);
  return Error::success();
}
