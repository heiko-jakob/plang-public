#include "CodeGen/Generator.h"

#include "llvm/IR/Intrinsics.h"
#include "llvm/Support/Path.h"
#include <cmath>

using namespace plang;
using namespace llvm;
using typed::Expression;

llvm::Type *Generator::floatType(const Type &type) {
  return type.isShortFloat() ? builder.getFloatTy() : builder.getDoubleTy();
}

void Generator::raiseIf(llvm::Value *condition, const char *name, Loc loc) {
  if (auto *known = dyn_cast<ConstantInt>(condition); known && known->isZero())
    return;
  BasicBlock *raise = block("raise"), *next = block("next");
  builder.CreateCondBr(condition, raise, next);
  builder.SetInsertPoint(raise);
  LineColumn position = source.position(loc);
  std::string where = sys::path::filename(source.file(loc).name()).str() + ":" +
                      std::to_string(position.line);
  call("plang_raise", {builder.CreateGlobalString(name, "condition"),
                       builder.CreateGlobalString(where, "where")})
      ->setDoesNotReturn();
  builder.CreateUnreachable();
  builder.SetInsertPoint(next);
}

// The bits a Fixed value can take, with its sign.
static unsigned bits(const plang::Type &type) { return type.binary ? 32 : 51; }

// The number base ** exponent.
static APInt powerOf(bool binary, unsigned exponent) {
  unsigned width = 4 * exponent + 8;
  APInt result(width, 1);
  if (binary)
    return result.shl(exponent);
  for (unsigned i = 0; i < exponent; ++i)
    result *= 10;
  return result;
}

// How a value changes its scale: it is multiplied by one number, then divided
// by another. The base may change too.
namespace {
struct Factors {
  APInt multiply, divide;

  Factors(const plang::Type &from, const plang::Type &to) {
    if (from.binary == to.binary) {
      int up = to.scale - from.scale;
      multiply = powerOf(to.binary, std::max(up, 0));
      divide = powerOf(to.binary, std::max(-up, 0));
      return;
    }
    auto product = [](const plang::Type &first, int up,
                      const plang::Type &second, int down) {
      APInt left = powerOf(first.binary, std::max(up, 0));
      APInt right = powerOf(second.binary, std::max(down, 0));
      unsigned width = left.getBitWidth() + right.getBitWidth();
      return left.zext(width) * right.zext(width);
    };
    multiply = product(to, to.scale, from, -from.scale);
    divide = product(from, from.scale, to, -to.scale);
  }

  // The integer width in which a value of so many bits can be calculated.
  unsigned width(unsigned valueBits) const {
    unsigned needed = std::max(valueBits + multiply.getActiveBits(),
                               divide.getActiveBits() + 1);
    return std::max<unsigned>(64, PowerOf2Ceil(needed));
  }
};
} // namespace

// Returns the value with the scale and base of another type, as an integer of
// the given width or more. Digits that do not fit behind the point are cut off.
llvm::Value *Generator::rescale(llvm::Value *value, const Type &from,
                                const Type &to, unsigned width) {
  Factors factors(from, to);
  width = std::max(width, factors.width(bits(from) + 1));
  IntegerType *type = builder.getIntNTy(width);
  value = builder.CreateSExt(value, type);
  if (!factors.multiply.isOne())
    value = builder.CreateMul(
        value, ConstantInt::get(type, factors.multiply.zextOrTrunc(width)));
  if (!factors.divide.isOne())
    value = builder.CreateSDiv(
        value, ConstantInt::get(type, factors.divide.zextOrTrunc(width)));
  return value;
}

// Raises FIXEDOVERFLOW if a result has more digits than PL/I allows. Only
// results of the highest precision can. Returns the value with 64 bits.
llvm::Value *Generator::checkFixed(llvm::Value *value, const Type &type,
                                   Loc loc) {
  if (type.precision == maxPrecision(Type::Fixed, type.binary)) {
    unsigned width = value->getType()->getIntegerBitWidth();
    int64_t most = type.binary ? INT32_MAX : 999999999999999;
    int64_t least = type.binary ? INT32_MIN : -most;
    llvm::Value *over =
        builder.CreateICmpSGT(value, builder.getInt(APInt(width, most, true)));
    llvm::Value *under =
        builder.CreateICmpSLT(value, builder.getInt(APInt(width, least, true)));
    raiseIf(builder.CreateOr(over, under), "FIXEDOVERFLOW", loc);
  }
  return builder.CreateTrunc(value, builder.getInt64Ty());
}

llvm::Value *Generator::checkFloat(llvm::Value *value, Loc loc) {
  auto *infinity = ConstantFP::getInfinity(value->getType());
  llvm::Value *size = builder.CreateUnaryIntrinsic(Intrinsic::fabs, value);
  raiseIf(builder.CreateFCmpOEQ(size, infinity), "OVERFLOW", loc);
  return value;
}

llvm::Value *Generator::convert(llvm::Value *value, const Type &from,
                                const Type &to) {
  if (to.kind == Type::Fixed) {
    if (from.kind == Type::Fixed)
      return builder.CreateTrunc(rescale(value, from, to, 64),
                                 builder.getInt64Ty());
    llvm::Type *type = builder.getDoubleTy();
    value = builder.CreateFPExt(value, type);
    double unit = std::pow(to.binary ? 2 : 10, std::abs(to.scale));
    if (to.scale > 0)
      value = builder.CreateFMul(value, ConstantFP::get(type, unit));
    else if (to.scale < 0)
      value = builder.CreateFDiv(value, ConstantFP::get(type, unit));
    return builder.CreateIntrinsic(Intrinsic::fptosi_sat,
                                   {builder.getInt64Ty(), type}, {value});
  }

  // To Float
  if (from.kind == Type::Float)
    return builder.CreateFPCast(value, floatType(to));
  llvm::Type *type = builder.getDoubleTy();
  value = builder.CreateSIToFP(value, type);
  double unit = std::pow(from.binary ? 2 : 10, std::abs(from.scale));
  if (from.scale > 0)
    value = builder.CreateFDiv(value, ConstantFP::get(type, unit));
  else if (from.scale < 0)
    value = builder.CreateFMul(value, ConstantFP::get(type, unit));
  return builder.CreateFPCast(value, floatType(to));
}

Generator::Value Generator::toCharacter(llvm::Value *value, const Type &from,
                                        const Type &to) {
  llvm::Value *text = buffer(to.length);
  llvm::Value *length = builder.getInt64(to.length);
  llvm::Value *precision = builder.getInt64(from.precision);
  if (from.kind == Type::Fixed)
    call("plang_fixed_text",
         {text, length, value, precision, builder.getInt64(from.scale)});
  else
    call("plang_float_text",
         {text, length, builder.CreateFPExt(value, builder.getDoubleTy()),
          precision});
  return {text, length};
}

llvm::Value *Generator::absolute(llvm::Value *value) {
  return builder.CreateSelect(
      builder.CreateICmpSLT(value, ConstantInt::get(value->getType(), 0)),
      builder.CreateNeg(value), value);
}

llvm::Value *Generator::fixedOperation(const Expression &source) {
  const Type &type = source.type;
  const Type &first = source.operands[0]->type;
  llvm::Value *left = number(*source.operands[0]);

  switch (source.operation) {
  case Expression::Negate:
    return checkFixed(builder.CreateNeg(left), type, source.loc);
  case Expression::Absolute:
    return checkFixed(absolute(left), type, source.loc);
  case Expression::PowerFixed: {
    llvm::Value *result = left;
    for (int64_t i = 1; i < source.operands[1]->integer; ++i)
      result = builder.CreateMul(result, left);
    return checkFixed(result, type, source.loc);
  }
  case Expression::Minimum:
  case Expression::Maximum: // the operands have the type of the result
    for (const auto &operand : drop_begin(source.operands)) {
      llvm::Value *right = number(*operand);
      llvm::Value *keep = source.operation == Expression::Minimum
                              ? builder.CreateICmpSLE(left, right)
                              : builder.CreateICmpSGE(left, right);
      left = builder.CreateSelect(keep, left, right);
    }
    return left;
  default:
    break;
  }

  const Type &second = source.operands[1]->type;
  llvm::Value *right = number(*source.operands[1]);
  switch (source.operation) {
  case Expression::Add:
  case Expression::Subtract:
  case Expression::Mod: {
    if (source.operation == Expression::Mod)
      raiseIf(builder.CreateICmpEQ(right, builder.getInt64(0)), "ZERODIVIDE",
              source.loc);
    // Both operands get the scale of the result.
    unsigned width = std::max(Factors(first, type).width(bits(first) + 1),
                              Factors(second, type).width(bits(second) + 1));
    left = rescale(left, first, type, width);
    right = rescale(right, second, type, width);
    if (source.operation == Expression::Mod) {
      // The remainder has the sign of the dividend, but MOD is never negative.
      left = builder.CreateSRem(left, right);
      left = builder.CreateSelect(
          builder.CreateICmpSLT(left, ConstantInt::get(left->getType(), 0)),
          builder.CreateAdd(left, absolute(right)), left);
    } else {
      left = source.operation == Expression::Add
                 ? builder.CreateAdd(left, right)
                 : builder.CreateSub(left, right);
    }
    return checkFixed(left, type, source.loc);
  }
  case Expression::Multiply: {
    // A decimal constant that became binary can have more than 31 digits, so 64
    // bits are only enough for a result that is not checked.
    bool checked = type.precision == maxPrecision(Type::Fixed, type.binary);
    llvm::Type *wide = checked ? builder.getInt128Ty() : builder.getInt64Ty();
    return checkFixed(builder.CreateMul(builder.CreateSExt(left, wide),
                                        builder.CreateSExt(right, wide)),
                      type, source.loc);
  }
  case Expression::Divide: {
    raiseIf(builder.CreateICmpEQ(right, builder.getInt64(0)), "ZERODIVIDE",
            source.loc);
    // left / right has the scale first - second. The digits that are missing
    // are added before the division.
    Type quotient = type;
    quotient.scale = type.scale + second.scale;
    left = rescale(left, first, quotient, 64);
    right = builder.CreateSExt(right, left->getType());
    return checkFixed(builder.CreateSDiv(left, right), type, source.loc);
  }
  default:
    llvm_unreachable("not an operation on FIXED values");
  }
}

llvm::Value *Generator::floatOperation(const Expression &source) {
  Loc loc = source.loc;
  llvm::Value *left = number(*source.operands[0]);
  llvm::Type *type = left->getType();
  switch (source.operation) {
  case Expression::Negate:
    return builder.CreateFNeg(left);
  case Expression::Absolute:
    return builder.CreateUnaryIntrinsic(Intrinsic::fabs, left);
  case Expression::Minimum:
  case Expression::Maximum:
    for (const auto &operand : drop_begin(source.operands)) {
      llvm::Value *right = number(*operand);
      llvm::Value *keep = source.operation == Expression::Minimum
                              ? builder.CreateFCmpOLE(left, right)
                              : builder.CreateFCmpOGE(left, right);
      left = builder.CreateSelect(keep, left, right);
    }
    return left;
  default:
    break;
  }

  llvm::Value *right = number(*source.operands[1]);
  Constant *zero = ConstantFP::get(type, 0);
  switch (source.operation) {
  case Expression::Add:
    return checkFloat(builder.CreateFAdd(left, right), loc);
  case Expression::Subtract:
    return checkFloat(builder.CreateFSub(left, right), loc);
  case Expression::Multiply:
    return checkFloat(builder.CreateFMul(left, right), loc);
  case Expression::Divide:
    raiseIf(builder.CreateFCmpOEQ(right, zero), "ZERODIVIDE", loc);
    return checkFloat(builder.CreateFDiv(left, right), loc);
  case Expression::Mod: {
    raiseIf(builder.CreateFCmpOEQ(right, zero), "ZERODIVIDE", loc);
    llvm::Value *rest = builder.CreateFRem(left, right);
    llvm::Value *size = builder.CreateUnaryIntrinsic(Intrinsic::fabs, right);
    return builder.CreateSelect(builder.CreateFCmpOLT(rest, zero),
                                builder.CreateFAdd(rest, size), rest);
  }
  case Expression::PowerInteger: {
    // 0 ** 0 and 0 ** -1 are errors in PL/I.
    llvm::Value *notPositive =
        builder.CreateICmpSLE(right, builder.getInt64(0));
    raiseIf(builder.CreateAnd(builder.CreateFCmpOEQ(left, zero), notPositive),
            "ERROR", loc);
    right = builder.CreateSIToFP(right, builder.getDoubleTy());
    break;
  }
  case Expression::Power: {
    // The logarithm of the base is needed, so it cannot be negative.
    llvm::Value *invalid =
        builder.CreateOr(builder.CreateFCmpOLT(left, zero),
                         builder.CreateAnd(builder.CreateFCmpOEQ(left, zero),
                                           builder.CreateFCmpOLE(right, zero)));
    raiseIf(invalid, "ERROR", loc);
    right = builder.CreateFPExt(right, builder.getDoubleTy());
    break;
  }
  default:
    llvm_unreachable("not an operation on FLOAT values");
  }
  left = builder.CreateFPExt(left, builder.getDoubleTy());
  llvm::Value *result =
      builder.CreateBinaryIntrinsic(Intrinsic::pow, left, right);
  return checkFloat(builder.CreateFPCast(result, type), loc);
}

Generator::Value Generator::load(const Type &type, llvm::Value *place,
                                 llvm::Value *length) {
  if (type.kind == Type::Character) {
    if (!type.varying)
      return {place, length};
    length = builder.CreateLoad(builder.getInt16Ty(), place);
    return {builder.CreateConstGEP1_64(builder.getInt8Ty(), place, 2),
            builder.CreateZExt(length, builder.getInt64Ty())};
  }
  llvm::Value *value = builder.CreateLoad(storageType(type), place);
  if (type.kind == Type::Fixed)
    value = builder.CreateSExt(value, builder.getInt64Ty());
  return {value};
}

Generator::Value Generator::pad(Value text, int length) {
  llvm::Value *size = builder.getInt64(length);
  llvm::Value *place = space(length, size);
  copy(place, size, text);
  return {place, size};
}

void Generator::copy(llvm::Value *target, llvm::Value *length, Value text) {
  llvm::Value *copied =
      builder.CreateBinaryIntrinsic(Intrinsic::umin, length, text.length);
  // The text can be a part of the target.
  builder.CreateMemMove(target, MaybeAlign(), text.value, MaybeAlign(), copied);
  builder.CreateMemSet(builder.CreateGEP(builder.getInt8Ty(), target, copied),
                       builder.getInt8(' '), builder.CreateSub(length, copied),
                       MaybeAlign());
}

Generator::Value Generator::concatenate(const Expression &source) {
  std::vector<Value> parts;
  llvm::Value *length = builder.getInt64(0);
  for (const auto &operand : source.operands) {
    parts.push_back(expression(*operand));
    length = builder.CreateAdd(length, parts.back().length);
  }
  llvm::Value *text = space(source.type.length, length);
  llvm::Value *place = text;
  for (const Value &part : parts) {
    builder.CreateMemCpy(place, MaybeAlign(), part.value, MaybeAlign(),
                         part.length);
    place = builder.CreateGEP(builder.getInt8Ty(), place, part.length);
  }
  return {text, length};
}

// If the start or the length do not fit, the result is what the manual says for
// the condition STRINGRANGE: only the part that lies inside the text.
Generator::Value Generator::substring(Value text, const Expression &start,
                                      const Expression *length) {
  auto lower = [&](llvm::Value *left, llvm::Value *right) {
    return builder.CreateBinaryIntrinsic(Intrinsic::smin, left, right);
  };
  auto higher = [&](llvm::Value *left, llvm::Value *right) {
    return builder.CreateBinaryIntrinsic(Intrinsic::smax, left, right);
  };
  llvm::Value *zero = builder.getInt64(0);
  llvm::Value *first = builder.CreateSub(number(start), builder.getInt64(1));
  // Offsets behind "text", from zero.
  llvm::Value *end = text.length;
  if (length)
    end = lower(end, builder.CreateAdd(first, number(*length)));
  first = lower(higher(first, zero), text.length);
  return {builder.CreateGEP(builder.getInt8Ty(), text.value, first),
          higher(builder.CreateSub(end, first), zero)};
}

llvm::Value *Generator::comparison(const Expression &source) {
  const Type &first = source.operands[0]->type;
  const Type &second = source.operands[1]->type;
  llvm::Value *left, *right;
  if (first.kind == Type::Character) {
    Value one = expression(*source.operands[0]);
    Value other = expression(*source.operands[1]);
    left = call("plang_compare",
                {one.value, one.length, other.value, other.length},
                builder.getInt64Ty());
    right = builder.getInt64(0);
  } else {
    left = number(*source.operands[0]);
    right = number(*source.operands[1]);
  }
  bool isFloat = first.kind == Type::Float;
  if (first.kind == Type::Fixed && first.scale != second.scale) {
    // The points are aligned at the longer fraction.
    Type common = first.scale > second.scale ? first : second;
    unsigned width = std::max(Factors(first, common).width(bits(first) + 1),
                              Factors(second, common).width(bits(second) + 1));
    left = rescale(left, first, common, width);
    right = rescale(right, second, common, width);
  }
  bool isBit = first.kind == Type::Bit;
  auto compare = [&](CmpInst::Predicate forFixed, CmpInst::Predicate forBit,
                     CmpInst::Predicate forFloat) {
    return isFloat ? builder.CreateFCmp(forFloat, left, right)
                   : builder.CreateICmp(isBit ? forBit : forFixed, left, right);
  };
  switch (source.operation) {
  case Expression::Equal:
    return compare(CmpInst::ICMP_EQ, CmpInst::ICMP_EQ, CmpInst::FCMP_OEQ);
  case Expression::NotEqual:
    return compare(CmpInst::ICMP_NE, CmpInst::ICMP_NE, CmpInst::FCMP_UNE);
  case Expression::Less:
    return compare(CmpInst::ICMP_SLT, CmpInst::ICMP_ULT, CmpInst::FCMP_OLT);
  case Expression::LessEqual:
    return compare(CmpInst::ICMP_SLE, CmpInst::ICMP_ULE, CmpInst::FCMP_OLE);
  case Expression::Greater:
    return compare(CmpInst::ICMP_SGT, CmpInst::ICMP_UGT, CmpInst::FCMP_OGT);
  case Expression::GreaterEqual:
    return compare(CmpInst::ICMP_SGE, CmpInst::ICMP_UGE, CmpInst::FCMP_OGE);
  default:
    llvm_unreachable("not a comparison");
  }
}

Generator::Value Generator::expression(const Expression &source) {
  const Type &type = source.type;
  switch (source.operation) {
  case Expression::Constant:
    if (type.kind == Type::Fixed)
      return {builder.getInt64(source.integer)};
    if (type.kind == Type::Float)
      return {ConstantFP::get(floatType(type), source.real)};
    if (type.kind == Type::Bit)
      return {builder.getInt1(source.integer)};
    return {builder.CreateGlobalString(source.text, "text", 0, &module,
                                       /*AddNull=*/false),
            builder.getInt64(source.text.size())};
  case Expression::Load:
    return load(type, address(source.variable),
                declaredLength(source.variable));
  case Expression::Call:
    return load(type, call(source), builder.getInt64(type.length));
  case Expression::Reference:
  case Expression::Copy:
  case Expression::EntryValue:
    llvm_unreachable("only an argument");
  case Expression::Convert: {
    const Type &from = source.operands[0]->type;
    if (from.kind == Type::Character)
      return pad(expression(*source.operands[0]), type.length);
    llvm::Value *value = number(*source.operands[0]);
    if (from.kind == Type::Bit && type.kind == Type::Fixed)
      return {builder.CreateZExt(value, builder.getInt64Ty())};
    if (from.kind == Type::Bit) {
      // DISPLAY writes 1, but PUT LIST writes '1'B.
      bool quoted = type.length == 4;
      auto text = [&](const char *value) {
        return builder.CreateGlobalString(value, "bit", 0, &module, false);
      };
      return {builder.CreateSelect(value, text(quoted ? "'1'B" : "1"),
                                   text(quoted ? "'0'B" : "0")),
              builder.getInt64(type.length)};
    }
    if (type.kind == Type::Character)
      return toCharacter(value, from, type);
    value = convert(value, from, type);
    return {type.kind == Type::Float ? checkFloat(value, source.loc) : value};
  }
  case Expression::Sign: {
    llvm::Value *value = number(*source.operands[0]);
    llvm::Value *zero = Constant::getNullValue(value->getType());
    bool isFloat = value->getType()->isFloatingPointTy();
    llvm::Value *above = isFloat ? builder.CreateFCmpOGT(value, zero)
                                 : builder.CreateICmpSGT(value, zero);
    llvm::Value *below = isFloat ? builder.CreateFCmpOLT(value, zero)
                                 : builder.CreateICmpSLT(value, zero);
    llvm::Type *integer = builder.getInt64Ty();
    return {builder.CreateSub(builder.CreateZExt(above, integer),
                              builder.CreateZExt(below, integer))};
  }
  case Expression::Equal:
  case Expression::NotEqual:
  case Expression::Less:
  case Expression::LessEqual:
  case Expression::Greater:
  case Expression::GreaterEqual:
    return {comparison(source)};
  case Expression::And:
  case Expression::Or: {
    // PL/I does not promise an order, so both sides are always calculated.
    llvm::Value *left = number(*source.operands[0]);
    llvm::Value *right = number(*source.operands[1]);
    return {source.operation == Expression::And
                ? builder.CreateAnd(left, right)
                : builder.CreateOr(left, right)};
  }
  case Expression::Concatenate:
    return concatenate(source);
  case Expression::Substring:
    return substring(expression(*source.operands[0]), *source.operands[1],
                     source.operands.size() == 3 ? source.operands[2].get()
                                                 : nullptr);
  case Expression::Length:
    return {expression(*source.operands[0]).length};
  case Expression::Index: {
    Value text = expression(*source.operands[0]);
    Value part = expression(*source.operands[1]);
    return {call("plang_index",
                 {text.value, text.length, part.value, part.length},
                 builder.getInt64Ty())};
  }
  case Expression::Not:
    return {builder.CreateNot(number(*source.operands[0]))};
  default:
    return {type.kind == Type::Fixed ? fixedOperation(source)
                                     : floatOperation(source)};
  }
}
