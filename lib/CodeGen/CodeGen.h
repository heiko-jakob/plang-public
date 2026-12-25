// Translates the typed tree to LLVM IR, and LLVM IR to an object file.
#pragma once

#include "Basic/Source.h"
#include "Sema/Program.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/Module.h"
#include "llvm/Support/Error.h"
#include "llvm/Target/TargetMachine.h"
#include <memory>

namespace plang {

// Fails if this LLVM cannot generate code for the target.
llvm::Expected<std::unique_ptr<llvm::TargetMachine>>
createTargetMachine(const llvm::Triple &triple);

std::unique_ptr<llvm::Module> generate(const typed::Program &program,
                                       const Source &source,
                                       const llvm::TargetMachine &machine,
                                       llvm::LLVMContext &context);

llvm::Error emitObject(llvm::Module &module, llvm::TargetMachine &machine,
                       llvm::raw_pwrite_stream &out);

} // namespace plang
