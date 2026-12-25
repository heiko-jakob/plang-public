// The work behind generate(): Statements.cpp has the program and its statements,
// Expressions.cpp the calculations.
#pragma once

#include "Basic/Source.h"
#include "Sema/Program.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Module.h"

namespace plang {

class Generator {
public:
  Generator(llvm::Module &module, const Source &source)
      : module(module), source(source), builder(module.getContext()),
        pointer(builder.getPtrTy()) {}

  void run(const typed::Program &program);

  void operator()(const typed::Assign &assign);
  void operator()(const typed::Display &display);
  void operator()(const typed::PutSkip &put);
  void operator()(const typed::PutList &put);

private:
  // A calculated value. Fixed values are 64-bit integers without their point,
  // Float values are float or double, and Character values are a pointer and a
  // 64-bit length.
  struct Value {
    llvm::Value *value;
    llvm::Value *length = nullptr;
  };

  Value expression(const typed::Expression &source);
  llvm::Value *number(const typed::Expression &source) {
    return expression(source).value;
  }
  llvm::Value *convert(llvm::Value *value, const Type &from, const Type &to);
  Value toCharacter(llvm::Value *value, const Type &from, const Type &to);
  llvm::Value *fixedOperation(const typed::Expression &source);
  llvm::Value *floatOperation(const typed::Expression &source);
  llvm::Value *absolute(llvm::Value *value);
  llvm::Value *rescale(llvm::Value *value, const Type &from, const Type &to,
                       unsigned width);
  llvm::Value *checkFixed(llvm::Value *value, const Type &type, Loc loc);
  llvm::Value *checkFloat(llvm::Value *value, Loc loc);

  // Ends the program with a message if the condition holds.
  void raiseIf(llvm::Value *condition, const char *name, Loc loc);

  // The type of a variable of this type in memory.
  llvm::Type *storageType(const Type &type);
  llvm::Type *floatType(const Type &type);
  llvm::Value *buffer(int length);
  llvm::GlobalVariable *file(const typed::File &file);
  llvm::CallInst *call(llvm::StringRef name,
                       llvm::ArrayRef<llvm::Value *> arguments);
  llvm::BasicBlock *block(const char *name);

  llvm::Module &module;
  const Source &source;
  llvm::IRBuilder<> builder;
  llvm::PointerType *pointer;
  std::vector<llvm::GlobalVariable *> files; // like Program::files
  llvm::DenseMap<const typed::Variable *, llvm::Value *> variables;
};

} // namespace plang
