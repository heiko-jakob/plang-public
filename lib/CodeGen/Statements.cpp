#include "CodeGen/Generator.h"

using namespace plang;
using namespace llvm;

// The runtime functions called here are declared in runtime/runtime.h.
CallInst *Generator::call(StringRef name, ArrayRef<llvm::Value *> arguments,
                          llvm::Type *result) {
  SmallVector<llvm::Type *> types;
  for (llvm::Value *argument : arguments)
    types.push_back(argument->getType());
  auto *type =
      FunctionType::get(result ? result : builder.getVoidTy(), types, false);
  return builder.CreateCall(module.getOrInsertFunction(name, type), arguments);
}

BasicBlock *Generator::block(const Twine &name) {
  return BasicBlock::Create(module.getContext(), name,
                            builder.GetInsertBlock()->getParent());
}

// Space for a temporary text of a fixed length. It is taken at the start of the
// procedure, so that a loop does not use up the stack.
llvm::Value *Generator::buffer(int length) {
  return atEntry(ArrayType::get(builder.getInt8Ty(), length), "buffer");
}

AllocaInst *Generator::atEntry(llvm::Type *type, const Twine &name) {
  BasicBlock &entry = builder.GetInsertBlock()->getParent()->getEntryBlock();
  return IRBuilder<>(&entry, entry.begin()).CreateAlloca(type, nullptr, name);
}

llvm::Value *Generator::space(int most, llvm::Value *length) {
  if (most <= 256)
    return buffer(most);
  if (!stack)
    stack = builder.CreateStackSave();
  return builder.CreateAlloca(builder.getInt8Ty(), length);
}

void Generator::releaseTexts() {
  if (stack)
    builder.CreateStackRestore(stack);
  stack = nullptr;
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
  case Type::Character: {
    auto *text = ArrayType::get(builder.getInt8Ty(), type.length);
    // The current length stands in front of the text.
    return type.varying ? StructType::get(builder.getInt16Ty(), text)
                        : static_cast<llvm::Type *>(text);
  }
  case Type::Bit: // one bit, only temporary so far
    return builder.getInt1Ty();
  case Type::Entry: // the function and its frame
    return StructType::get(pointer, pointer);
  }
  llvm_unreachable("unknown type");
}

void Generator::operator()(const typed::Assign &assign) {
  const Type &type = assign.target->type;
  llvm::Value *target = address(assign.target);
  Value value = expression(*assign.value);
  llvm::Value *length = declaredLength(assign.target);
  if (!assign.start) {
    store(type, target, length, value);
    return;
  }
  Value part =
      substring(load(type, target, length), *assign.start, assign.length.get());
  copy(part.value, part.length, value);
}

void Generator::store(const Type &type, llvm::Value *place, llvm::Value *length,
                      Value value) {
  if (type.kind != Type::Character) {
    if (type.kind == Type::Fixed)
      value.value = builder.CreateTrunc(value.value, storageType(type));
    builder.CreateStore(value.value, place);
  } else if (type.varying) {
    length =
        builder.CreateBinaryIntrinsic(Intrinsic::umin, value.length, length);
    builder.CreateMemMove(
        builder.CreateConstGEP1_64(builder.getInt8Ty(), place, 2), MaybeAlign(),
        value.value, MaybeAlign(), length);
    builder.CreateStore(builder.CreateTrunc(length, builder.getInt16Ty()),
                        place);
  } else {
    copy(place, length, value);
  }
}

void Generator::operator()(const typed::CallStatement &statement) {
  call(*statement.call, /*needsResult=*/false);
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
  for (const typed::Statement &statement : statements) {
    std::visit(*this, statement.content);
    releaseTexts();
  }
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
  jumpTo(jump.label);
  afterJump();
}

void Generator::operator()(const typed::If &branch) {
  BasicBlock *thenBlock = block("then"), *elseBlock = block("else"),
             *end = block("endif");
  llvm::Value *condition = number(*branch.condition);
  releaseTexts();
  builder.CreateCondBr(condition, thenBlock, elseBlock);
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
  if (count > 1)
    active = atEntry(builder.getInt32Ty(), "specification");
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
    llvm::Value *condition = builder.getTrue();
    if (specification.condition)
      condition = number(*specification.condition);
    releaseTexts();
    builder.CreateCondBr(condition, bodyBlock, starts[i + 1]);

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

void Generator::operator()(const typed::Return &result) {
  if (result.value) {
    // CALL can call a function too, and then nobody needs the result.
    const Type &type = current->entry.result;
    llvm::Value *place = builder.GetInsertBlock()->getParent()->getArg(1);
    Value value = expression(*result.value);
    BasicBlock *give = block("result"), *end = block("return");
    builder.CreateCondBr(builder.CreateIsNull(place), end, give);
    builder.SetInsertPoint(give);
    store(type, place, builder.getInt64(type.length), value);
    builder.CreateBr(end);
    builder.SetInsertPoint(end);
  }
  builder.CreateRetVoid();
  afterJump();
}

void Generator::operator()(const typed::Stop &) {
  call("plang_stop", {})->setDoesNotReturn();
  builder.CreateUnreachable();
  afterJump();
}
