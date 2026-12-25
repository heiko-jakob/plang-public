#include "CodeGen/Generator.h"

#include "llvm/IR/Intrinsics.h"

using namespace plang;
using namespace llvm;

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

void Generator::run(const typed::Program &program) {
  for (const typed::File &used : program.files)
    files.push_back(file(used));

  for (const auto &procedure : program.procedures) {
    size_t count = 2 + 2 * procedure->parameters.size();
    SmallVector<llvm::Type *> types(count, pointer);
    for (size_t i = 3; i < count; i += 2)
      types[i] = builder.getInt64Ty();
    std::string name = procedure->name;
    for (auto *outer = procedure->outer; outer; outer = outer->outer)
      name = outer->name + "." + name;
    auto *function =
        Function::Create(FunctionType::get(builder.getVoidTy(), types, false),
                         procedure->outer ? GlobalValue::InternalLinkage
                                          : GlobalValue::ExternalLinkage,
                         name, module);
    // GO TO out of a procedure needs this on every function it can leave.
    function->setUWTableKind(UWTableKind::Default);
    functions[procedure.get()] = function;

    // The frame, and the static variables
    std::vector<llvm::Type *> parts = {pointer};
    for (const auto &variable : procedure->variables) {
      if (variable->storage == typed::Variable::Static) {
        llvm::Type *type = storageType(variable->type);
        staticVariables[variable.get()] = new GlobalVariable(
            module, type, /*isConstant=*/false, GlobalValue::InternalLinkage,
            Constant::getNullValue(type), name + "." + variable->name);
      } else if (variable->captured) {
        bool isAddress = variable->storage != typed::Variable::Automatic;
        fields[variable.get()] = parts.size();
        parts.push_back(isAddress ? pointer : storageType(variable->type));
      }
    }
    frames[procedure.get()] = StructType::get(module.getContext(), parts);
  }

  for (const auto &procedure : program.procedures)
    define(*procedure);

  // The runtime starts here.
  auto *start =
      Function::Create(FunctionType::get(builder.getVoidTy(), false),
                       GlobalValue::InternalLinkage, "plang.start", module);
  start->setUWTableKind(UWTableKind::Default);
  builder.SetInsertPoint(
      BasicBlock::Create(module.getContext(), "entry", start));
  current = nullptr;
  body(program.setup);
  Constant *none = ConstantPointerNull::get(pointer);
  builder.CreateCall(functions[program.procedures[0].get()], {none, none});
  builder.CreateRetVoid();
  new GlobalVariable(module, pointer, /*isConstant=*/true,
                     GlobalValue::ExternalLinkage, start, "plang_main");
}

void Generator::define(const typed::Procedure &procedure) {
  current = &procedure;
  variables.clear();
  labels.clear();
  stacks.clear();
  landing = nullptr;
  Function *function = functions[&procedure];
  builder.SetInsertPoint(
      BasicBlock::Create(module.getContext(), "entry", function));

  createVariables(procedure);
  block(*procedure.block);
  builder.CreateRetVoid();
}

void Generator::createVariables(const typed::Procedure &procedure) {
  Function *function = functions[&procedure];
  ownFrame = builder.CreateAlloca(frames[&procedure], nullptr, "frame");
  builder.CreateStore(function->getArg(0), ownFrame);
  for (const auto &variable : procedure.variables) {
    bool isAutomatic = variable->storage == typed::Variable::Automatic;
    if (variable->storage == typed::Variable::Static)
      continue;
    if (!variable->captured)
      variables[variable.get()] = builder.CreateAlloca(
          isAutomatic ? storageType(variable->type) : pointer, nullptr,
          variable->name);
    if (isAutomatic && variable->type.varying)
      builder.CreateStore(builder.getInt16(0), slot(variable.get()));
  }
  unsigned next = 2;
  for (const typed::Variable *parameter : procedure.parameters) {
    builder.CreateStore(function->getArg(next), slot(parameter));
    if (parameter->length)
      builder.CreateStore(
          builder.CreateTrunc(function->getArg(next + 1), builder.getInt32Ty()),
          slot(parameter->length));
    next += 2;
  }
}

llvm::Value *Generator::frame(const typed::Procedure *procedure) {
  if (procedure == current)
    return ownFrame;
  llvm::Value *result = builder.GetInsertBlock()->getParent()->getArg(0);
  for (auto *outer = current->outer; outer != procedure; outer = outer->outer)
    result = builder.CreateLoad(pointer, result);
  return result;
}

llvm::Value *Generator::slot(const typed::Variable *variable) {
  if (variable->storage == typed::Variable::Static)
    return staticVariables[variable];
  if (!variable->captured)
    return variables[variable];
  return builder.CreateStructGEP(frames[variable->owner],
                                 frame(variable->owner), fields[variable],
                                 variable->name);
}

llvm::Value *Generator::address(const typed::Variable *variable) {
  llvm::Value *place = slot(variable);
  bool isAddress = variable->storage == typed::Variable::Parameter ||
                   variable->storage == typed::Variable::Dynamic;
  return isAddress ? builder.CreateLoad(pointer, place) : place;
}

llvm::Value *Generator::declaredLength(const typed::Variable *variable) {
  if (!variable->length)
    return builder.getInt64(variable->type.length);
  return builder.CreateSExt(
      builder.CreateLoad(builder.getInt32Ty(), slot(variable->length)),
      builder.getInt64Ty());
}

void Generator::operator()(const typed::Allocate &allocate) {
  const typed::Variable *variable = allocate.variable;
  llvm::Value *length = declaredLength(variable);
  if (variable->type.varying)
    length = builder.CreateAdd(length, builder.getInt64(2));
  AllocaInst *place =
      builder.CreateAlloca(builder.getInt8Ty(), length, variable->name);
  place->setAlignment(Align(2));
  if (variable->type.varying)
    builder.CreateStore(builder.getInt16(0), place);
  builder.CreateStore(place, slot(variable));
}

// The first call in a procedure creates the landing block, which can lead to
// blocks that come later.
llvm::Value *Generator::stackSlot(const typed::Block *block) {
  llvm::Value *&slot = stacks[block];
  if (!slot)
    slot = atEntry(pointer, "stack");
  return slot;
}

void Generator::block(const typed::Block &source) {
  body(source.setup);
  if (source.isTarget)
    builder.CreateStore(builder.CreateStackSave(), stackSlot(&source));
  body(source.body);
}

// Variables with a calculated length take space on the stack, which is given
// back when the block ends.
void Generator::operator()(const typed::Begin &begin) {
  bool allocates =
      any_of(begin.block->setup, [](const typed::Statement &statement) {
        return std::holds_alternative<typed::Allocate>(statement.content);
      });
  llvm::Value *before = nullptr;
  if (allocates) {
    before = atEntry(pointer, "before");
    builder.CreateStore(builder.CreateStackSave(), before);
  }
  block(*begin.block);
  if (allocates)
    builder.CreateStackRestore(builder.CreateLoad(pointer, before));
}

void Generator::jumpTo(const typed::Label *label) {
  if (label->owner != current) {
    // Every procedure can have several labels like this one.
    call("plang_goto", {frame(label->owner), builder.getInt64(number(label))})
        ->setDoesNotReturn();
    builder.CreateUnreachable();
    return;
  }
  if (label->fromBlock || label->fromProcedure)
    builder.CreateStackRestore(
        builder.CreateLoad(pointer, stackSlot(label->block)));
  builder.CreateBr(labelBlock(label));
}

static bool isTarget(const typed::Procedure &procedure) {
  return any_of(procedure.labels,
                [](const auto &label) { return label->fromProcedure; });
}

unsigned Generator::number(const typed::Label *label) {
  return find_if(label->owner->labels,
                 [&](const auto &other) { return other.get() == label; }) -
         label->owner->labels.begin();
}

// GO TO from an inner procedure comes here, after the runtime has left the
// procedures in between. It can also be meant for a procedure further out.
BasicBlock *Generator::landingBlock() {
  if (landing)
    return landing;
  IRBuilderBase::InsertPointGuard guard(builder);
  landing = block("landing");
  BasicBlock *mine = block("mine"), *other = block("other");
  builder.SetInsertPoint(landing);
  auto *type = StructType::get(pointer, builder.getInt32Ty());
  LandingPadInst *pad = builder.CreateLandingPad(type, 0);
  pad->setCleanup(true);
  llvm::Value *target = call("plang_goto_frame", {}, pointer);
  builder.CreateCondBr(builder.CreateICmpEQ(target, ownFrame), mine, other);
  builder.SetInsertPoint(other);
  builder.CreateResume(pad);

  builder.SetInsertPoint(mine);
  llvm::Value *label = call("plang_goto_label", {}, builder.getInt64Ty());
  BasicBlock *unknown = block("unknown");
  SwitchInst *choice = builder.CreateSwitch(label, unknown);
  builder.SetInsertPoint(unknown);
  builder.CreateUnreachable();
  for (const auto &possible : current->labels) {
    if (!possible->fromProcedure)
      continue;
    BasicBlock *arrive = block("arrive");
    choice->addCase(builder.getInt64(number(possible.get())), arrive);
    builder.SetInsertPoint(arrive);
    jumpTo(possible.get());
  }
  return landing;
}

void Generator::invoke(FunctionType *type, llvm::Value *function,
                       ArrayRef<llvm::Value *> arguments) {
  if (!current || !isTarget(*current)) {
    builder.CreateCall(type, function, arguments);
    return;
  }
  Function *caller = builder.GetInsertBlock()->getParent();
  caller->setPersonalityFn(cast<Constant>(
      module
          .getOrInsertFunction("__gcc_personality_v0",
                               FunctionType::get(builder.getInt32Ty(), true))
          .getCallee()));
  BasicBlock *next = block("called");
  builder.CreateInvoke(type, function, next, landingBlock(), arguments);
  builder.SetInsertPoint(next);
}

llvm::Value *Generator::entryValue(const typed::Expression &source) {
  if (source.variable)
    return address(source.variable);
  llvm::Type *type = storageType(source.type);
  llvm::Value *place = atEntry(type, "entry");
  builder.CreateStore(functions[source.procedure], place);
  builder.CreateStore(frame(source.procedure->outer),
                      builder.CreateStructGEP(type, place, 1));
  return place;
}

Generator::Value Generator::argument(const typed::Expression &source) {
  const Type &type = source.type;
  llvm::Value *none = builder.getInt64(0);
  bool isText = type.kind == Type::Character;
  if (source.operation == typed::Expression::EntryValue)
    return {entryValue(source), none};
  if (source.operation == typed::Expression::Reference)
    return {address(source.variable),
            isText ? declaredLength(source.variable) : none};

  Value value = expression(*source.operands[0]);
  if (!type.adjustable) {
    llvm::Value *place = atEntry(storageType(type), "argument");
    llvm::Value *length = builder.getInt64(type.length);
    store(type, place, length, value);
    return {place, isText ? length : none};
  }
  llvm::Value *size = value.length;
  int most = source.operands[0]->type.length;
  if (type.varying)
    size = builder.CreateAdd(size, builder.getInt64(2));
  llvm::Value *place = space(most + 2, size);
  store(type, place, value.length, value);
  return {place, value.length};
}

llvm::Value *Generator::call(const typed::Expression &source,
                             bool needsResult) {
  const Type &result = source.type;
  llvm::Value *function, *itsFrame;
  if (source.procedure) {
    function = functions[source.procedure];
    itsFrame = frame(source.procedure->outer);
  } else {
    llvm::Value *entry = address(source.variable);
    function = builder.CreateLoad(pointer, entry);
    itsFrame = builder.CreateLoad(
        pointer,
        builder.CreateStructGEP(storageType(source.variable->type), entry, 1));
  }
  llvm::Value *place = ConstantPointerNull::get(pointer);
  if (needsResult) {
    place = atEntry(storageType(result), "result");
    if (result.varying) // in case the function ends without a value
      builder.CreateStore(builder.getInt16(0), place);
  }

  SmallVector<llvm::Value *> arguments = {itsFrame, place};
  SmallVector<llvm::Type *> types = {pointer, pointer};
  for (const auto &operand : source.operands) {
    Value value = argument(*operand);
    arguments.append({value.value, value.length});
    types.append({pointer, builder.getInt64Ty()});
  }
  invoke(FunctionType::get(builder.getVoidTy(), types, false), function,
         arguments);
  return place;
}
