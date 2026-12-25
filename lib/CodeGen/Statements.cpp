#include "CodeGen/Generator.h"

using namespace plang;
using namespace llvm;

// The runtime functions called here are declared in runtime/runtime.h.
CallInst *Generator::call(StringRef name, ArrayRef<llvm::Value *> arguments) {
  SmallVector<llvm::Type *> types;
  for (llvm::Value *argument : arguments)
    types.push_back(argument->getType());
  auto *type = FunctionType::get(builder.getVoidTy(), types, false);
  return builder.CreateCall(module.getOrInsertFunction(name, type), arguments);
}

BasicBlock *Generator::block(const char *name) {
  return BasicBlock::Create(module.getContext(), name,
                            builder.GetInsertBlock()->getParent());
}

// Space for a temporary text of a fixed length. It is taken at the start of the
// procedure, so that a loop does not use up the stack.
llvm::Value *Generator::buffer(int length) {
  BasicBlock &entry = builder.GetInsertBlock()->getParent()->getEntryBlock();
  IRBuilder<> atEntry(&entry, entry.begin());
  return atEntry.CreateAlloca(ArrayType::get(builder.getInt8Ty(), length),
                              nullptr, "buffer");
}

llvm::Type *Generator::storageType(const Type &type) {
  switch (type.kind) {
  case Type::Fixed:
    // As in F: up to 15 binary digits take two bytes, more take four. Decimal
    // values are only temporary so far.
    return !type.binary          ? builder.getInt64Ty()
           : type.precision > 15 ? builder.getInt32Ty()
                                 : builder.getInt16Ty();
  case Type::Float:
    return floatType(type);
  case Type::Character:
  case Type::Bit:
    break;
  }
  llvm_unreachable("this type has no variables yet");
}

// Creates a PlangFile, see runtime/runtime.h.
GlobalVariable *Generator::file(const typed::File &file) {
  Constant *name = builder.CreateGlobalString(file.ddname, "ddname", 0, &module);
  Constant *closed = ConstantPointerNull::get(pointer);
  Constant *value = ConstantStruct::getAnon({name, closed});
  return new GlobalVariable(module, value->getType(), /*isConstant=*/false,
                            GlobalValue::InternalLinkage, value,
                            "file." + file.name);
}

void Generator::operator()(const typed::Assign &assign) {
  llvm::Value *value = number(*assign.value);
  if (assign.target->type.kind == Type::Fixed)
    value = builder.CreateTrunc(value, storageType(assign.target->type));
  builder.CreateStore(value, variables[assign.target]);
}

void Generator::operator()(const typed::Display &display) {
  Value message = expression(*display.message);
  call("plang_display", {message.value, message.length});
}

void Generator::operator()(const typed::PutSkip &put) {
  llvm::Value *lines = number(*put.lines);
  call("plang_put_skip", {files[put.file], lines});
}

void Generator::operator()(const typed::PutList &put) {
  Value value = expression(*put.value);
  call("plang_put_list_char", {files[put.file], value.value, value.length});
}

void Generator::run(const typed::Program &program) {
  auto *type = FunctionType::get(builder.getVoidTy(), false);
  auto *procedure = Function::Create(type, GlobalValue::ExternalLinkage,
                                     program.name, module);
  builder.SetInsertPoint(
      BasicBlock::Create(module.getContext(), "entry", procedure));
  for (const typed::File &used : program.files)
    files.push_back(file(used));
  for (const auto &variable : program.variables)
    variables[variable.get()] = builder.CreateAlloca(
        storageType(variable->type), nullptr, variable->name);
  for (const typed::Statement &statement : program.body)
    std::visit(*this, statement);
  builder.CreateRetVoid();

  // Tells the runtime which procedure to start.
  new GlobalVariable(module, pointer, /*isConstant=*/true,
                     GlobalValue::ExternalLinkage, procedure, "plang_main");
}
