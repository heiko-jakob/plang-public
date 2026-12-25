#include "CodeGen/CodeGen.h"

#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/LegacyPassManager.h"
#include "llvm/IR/Verifier.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/TargetSelect.h"

using namespace plang;
using namespace llvm;

namespace {
// The runtime functions called here are declared in runtime/runtime.h.
class Generator {
public:
  Generator(Module &module)
      : module(module), builder(module.getContext()),
        pointer(builder.getPtrTy()) {}

  void run(const typed::Program &program);

  void operator()(const typed::Display &display) {
    call("plang_display", {text(display.text), length(display.text)});
  }

  void operator()(const typed::PutSkip &put) {
    call("plang_put_skip", {files[put.file], builder.getInt64(put.lines)});
  }

  void operator()(const typed::PutListCharacter &put) {
    call("plang_put_list_char",
         {files[put.file], text(put.text), length(put.text)});
  }

private:
  // Creates a PlangFile, see runtime/runtime.h.
  GlobalVariable *file(const typed::File &file) {
    Constant *name = builder.CreateGlobalString(file.ddname, "ddname", 0, &module);
    Constant *closed = ConstantPointerNull::get(pointer);
    Constant *value = ConstantStruct::getAnon({name, closed});
    return new GlobalVariable(module, value->getType(), /*isConstant=*/false,
                              GlobalValue::InternalLinkage, value,
                              "file." + file.name);
  }

  Value *text(StringRef value) {
    return builder.CreateGlobalString(value, "text", 0, &module,
                                      /*AddNull=*/false);
  }
  Value *length(StringRef value) { return builder.getInt64(value.size()); }

  void call(StringRef name, ArrayRef<Value *> arguments) {
    SmallVector<Type *> types;
    for (Value *argument : arguments)
      types.push_back(argument->getType());
    auto *type = FunctionType::get(builder.getVoidTy(), types, false);
    builder.CreateCall(module.getOrInsertFunction(name, type), arguments);
  }

  Module &module;
  IRBuilder<> builder;
  PointerType *pointer;
  std::vector<GlobalVariable *> files; // like Program::files
};
} // namespace

void Generator::run(const typed::Program &program) {
  auto *type = FunctionType::get(builder.getVoidTy(), false);
  auto *procedure = Function::Create(type, GlobalValue::ExternalLinkage,
                                     program.name, module);
  builder.SetInsertPoint(
      BasicBlock::Create(module.getContext(), "entry", procedure));
  for (const typed::File &used : program.files)
    files.push_back(file(used));
  for (const typed::Action &action : program.actions)
    std::visit(*this, action);
  builder.CreateRetVoid();

  // Tells the runtime which procedure to start.
  new GlobalVariable(module, pointer, /*isConstant=*/true,
                     GlobalValue::ExternalLinkage, procedure, "plang_main");
}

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
  // The oldest processor each target supports, as in runtime/CMakeLists.txt.
  StringRef processor = triple.isSystemZ()               ? "z196"
                        : triple.getArch() == Triple::x86_64 ? "x86-64"
                                                             : "generic";
  return std::unique_ptr<TargetMachine>(target->createTargetMachine(
      triple, processor, "", TargetOptions(), Reloc::PIC_));
}

std::unique_ptr<Module> plang::generate(const typed::Program &program,
                                        StringRef sourceName,
                                        const TargetMachine &machine,
                                        LLVMContext &context) {
  auto module = std::make_unique<Module>(sourceName, context);
  module->setTargetTriple(machine.getTargetTriple());
  module->setDataLayout(machine.createDataLayout());
  // Linux distributions link programs as position-independent by default.
  module->setPICLevel(PICLevel::BigPIC);
  module->setPIELevel(PIELevel::Large);
  Generator(*module).run(program);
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
