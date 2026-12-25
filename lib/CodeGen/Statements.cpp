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

BasicBlock *Generator::block(const Twine &name) {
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
  Constant *name =
      builder.CreateGlobalString(file.ddname, "ddname", 0, &module);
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

void Generator::body(const typed::Body &statements) {
  for (const typed::Statement &statement : statements)
    std::visit(*this, statement.content);
}

BasicBlock *Generator::labelBlock(const typed::Label *label) {
  BasicBlock *&result = labels[label];
  if (!result)
    result = block(label->name);
  return result;
}

void Generator::operator()(const typed::Label *label) {
  BasicBlock *place = labelBlock(label);
  builder.CreateBr(place);
  builder.SetInsertPoint(place);
}

void Generator::operator()(const typed::GoTo &jump) {
  builder.CreateBr(labelBlock(jump.label));
  afterJump();
}

void Generator::operator()(const typed::If &branch) {
  BasicBlock *thenBlock = block("then"), *elseBlock = block("else"),
             *end = block("endif");
  builder.CreateCondBr(number(*branch.condition), thenBlock, elseBlock);
  builder.SetInsertPoint(thenBlock);
  body(branch.thenBody);
  builder.CreateBr(end);
  builder.SetInsertPoint(elseBlock);
  body(branch.elseBody);
  builder.CreateBr(end);
  builder.SetInsertPoint(end);
}

// All specifications share one copy of the body. If there are several, a
// variable tells which one goes on after it.
void Generator::operator()(const typed::Loop &loop) {
  size_t count = loop.specifications.size();
  BasicBlock *bodyBlock = block("do"), *next = block("next");
  std::vector<BasicBlock *> starts, nexts;
  for (size_t i = 0; i < count; ++i)
    starts.push_back(block("start"));
  starts.push_back(block("enddo"));

  llvm::Value *active = nullptr;
  if (count > 1) {
    BasicBlock &entry = builder.GetInsertBlock()->getParent()->getEntryBlock();
    active = IRBuilder<>(&entry, entry.begin())
                 .CreateAlloca(builder.getInt32Ty(), nullptr, "specification");
  }
  builder.CreateBr(starts[0]);
  for (size_t i = 0; i < count; ++i) {
    const typed::Loop::Specification &specification = loop.specifications[i];
    builder.SetInsertPoint(starts[i]);
    if (active)
      builder.CreateStore(builder.getInt32(i), active);
    body(specification.start);
    BasicBlock *test = block("test");
    builder.CreateBr(test);
    builder.SetInsertPoint(test);
    if (specification.condition)
      builder.CreateCondBr(number(*specification.condition), bodyBlock,
                           starts[i + 1]);
    else
      builder.CreateBr(bodyBlock);

    if (!specification.repeats) {
      nexts.push_back(starts[i + 1]);
      continue;
    }
    nexts.push_back(block("step"));
    builder.SetInsertPoint(nexts.back());
    body(specification.next);
    builder.CreateBr(test);
  }

  builder.SetInsertPoint(bodyBlock);
  body(loop.body);
  builder.CreateBr(next);
  builder.SetInsertPoint(next);
  if (active) {
    SwitchInst *choice = builder.CreateSwitch(
        builder.CreateLoad(builder.getInt32Ty(), active), nexts[0]);
    for (size_t i = 1; i < count; ++i)
      choice->addCase(builder.getInt32(i), nexts[i]);
  } else {
    builder.CreateBr(nexts[0]);
  }
  builder.SetInsertPoint(starts[count]);
}

void Generator::operator()(const typed::Return &) {
  builder.CreateRetVoid();
  afterJump();
}

void Generator::operator()(const typed::Stop &) {
  call("plang_stop", {})->setDoesNotReturn();
  builder.CreateUnreachable();
  afterJump();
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
  body(program.body);
  builder.CreateRetVoid();

  // Tells the runtime which procedure to start.
  new GlobalVariable(module, pointer, /*isConstant=*/true,
                     GlobalValue::ExternalLinkage, procedure, "plang_main");
}
