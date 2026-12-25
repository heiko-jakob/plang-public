// The work behind generate(): Statements.cpp has the program and its
// statements, Expressions.cpp the calculations.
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
  void operator()(const typed::GoTo &jump);
  void operator()(const typed::If &branch);
  void operator()(const typed::Label *label);
  void operator()(const typed::Loop &loop);
  void operator()(const typed::PutSkip &put);
  void operator()(const typed::PutList &put);
  void operator()(const typed::Return &);
  void operator()(const typed::Stop &);

private:
  // A calculated value. Fixed values are 64-bit integers without their point,
  // Float values are float or double, Bit(1) values have the type i1, and
  // Character values are a pointer and a 64-bit length.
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
  llvm::Value *comparison(const typed::Expression &source);
  Value load(const typed::Variable *variable);
  Value concatenate(const typed::Expression &source);
  Value substring(Value text, const typed::Expression &start,
                  const typed::Expression *length);
  // Copies a text to a place of the given length, and fills it with blanks.
  void copy(llvm::Value *target, llvm::Value *length, Value text);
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
  // Gives back the stack space that a statement took for long texts. Code after
  // it cannot use texts from before.
  void releaseTexts();
  llvm::GlobalVariable *file(const typed::File &file);
  llvm::CallInst *call(llvm::StringRef name,
                       llvm::ArrayRef<llvm::Value *> arguments,
                       llvm::Type *result = nullptr);
  llvm::BasicBlock *block(const llvm::Twine &name);
  llvm::BasicBlock *labelBlock(const typed::Label *label);
  // Continues in a new block after a jump. What follows cannot be reached,
  // unless it has a label.
  void afterJump() { builder.SetInsertPoint(block("after")); }
  void body(const typed::Body &statements);

  llvm::Module &module;
  const Source &source;
  llvm::IRBuilder<> builder;
  llvm::PointerType *pointer;
  llvm::Value *stack = nullptr; // before the current statement took space
  std::vector<llvm::GlobalVariable *> files; // like Program::files
  llvm::DenseMap<const typed::Variable *, llvm::Value *> variables;
  llvm::DenseMap<const typed::Label *, llvm::BasicBlock *> labels;
};

} // namespace plang
