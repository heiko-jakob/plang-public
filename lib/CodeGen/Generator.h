// The work behind generate(): Procedures.cpp has the program, its procedures
// and variables, Statements.cpp the statements, Expressions.cpp the
// calculations.
//
// Every PL/I procedure is a function that returns nothing and gets
// - the frame of the procedure around it, see "frames",
// - the place for its result, which can be null,
// - for each argument its address and, for a text, its length.
// All arguments look like this, so that a parameter of the wrong type cannot
// shift the others.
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

  void operator()(const typed::Allocate &allocate);
  void operator()(const typed::Assign &assign);
  void operator()(const typed::Begin &begin);
  void operator()(const typed::CallStatement &statement);
  void operator()(const typed::Display &display);
  void operator()(const typed::GoTo &jump);
  void operator()(const typed::If &branch);
  void operator()(const typed::Label *label);
  void operator()(const typed::Loop &loop);
  void operator()(const typed::PutSkip &put);
  void operator()(const typed::PutList &put);
  void operator()(const typed::Return &result);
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
  // The value of a variable of this type at the place.
  Value load(const Type &type, llvm::Value *place, llvm::Value *length);
  void store(const Type &type, llvm::Value *place, llvm::Value *length,
             Value value);
  Value concatenate(const typed::Expression &source);
  Value substring(Value text, const typed::Expression &start,
                  const typed::Expression *length);
  // Copies a text to a place of the given length, and fills it with blanks.
  void copy(llvm::Value *target, llvm::Value *length, Value text);
  // Copies a text into a temporary one of the given length.
  Value pad(Value text, int length);

  // Calls a procedure and returns the place of its result, or null if the
  // result is not needed.
  llvm::Value *call(const typed::Expression &source, bool needsResult = true);
  // The address and the length of an argument.
  Value argument(const typed::Expression &source);
  llvm::Value *entryValue(const typed::Expression &source);

  // Procedures.cpp
  void define(const typed::Procedure &procedure);
  void createVariables(const typed::Procedure &procedure);
  void block(const typed::Block &source);
  // The place where the address or the value of a variable is kept.
  llvm::Value *slot(const typed::Variable *variable);
  llvm::Value *address(const typed::Variable *variable);
  // The length of a text variable, or the highest one if it varies.
  llvm::Value *declaredLength(const typed::Variable *variable);
  // The frame of a procedure around the current one, or of itself.
  llvm::Value *frame(const typed::Procedure *procedure);
  void jumpTo(const typed::Label *label);
  // The place of a label in its procedure.
  static unsigned number(const typed::Label *label);
  void invoke(llvm::FunctionType *type, llvm::Value *function,
              llvm::ArrayRef<llvm::Value *> arguments);
  llvm::BasicBlock *landingBlock();
  llvm::AllocaInst *atEntry(llvm::Type *type, const llvm::Twine &name);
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
  // The same for a length that is at most "most", but maybe calculated.
  llvm::Value *space(int most, llvm::Value *length);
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
  llvm::DenseMap<const typed::Procedure *, llvm::Function *> functions;
  llvm::DenseMap<const typed::Variable *, llvm::Value *> staticVariables;

  // A frame is a record with the variables that inner procedures use. It begins
  // with the address of the frame of the procedure around it.
  llvm::DenseMap<const typed::Procedure *, llvm::StructType *> frames;
  llvm::DenseMap<const typed::Variable *, unsigned> fields;

  // Of the current procedure:
  const typed::Procedure *current = nullptr;
  llvm::Value *ownFrame = nullptr;
  llvm::BasicBlock *landing = nullptr;
  llvm::DenseMap<const typed::Variable *, llvm::Value *> variables;
  llvm::DenseMap<const typed::Label *, llvm::BasicBlock *> labels;
  // Keep the stack pointer of blocks that GO TO can return to.
  // Where a block keeps the stack pointer that GO TO restores.
  llvm::Value *stackSlot(const typed::Block *block);
  llvm::DenseMap<const typed::Block *, llvm::Value *> stacks;
};

} // namespace plang
