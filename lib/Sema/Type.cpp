#include "Sema/Type.h"

#include <algorithm>
#include <cstdlib>

using namespace plang;

Type Type::fixed(bool binary, int precision, int scale) {
  return {Fixed, binary, precision, scale, 0};
}
Type Type::floating(bool binary, int precision) {
  return {Float, binary, precision, 0, 0};
}
Type Type::character(int length, bool varying) {
  return {Character, false, 0, 0, std::min(length, maxLength), varying};
}
Type Type::bit(int length) { return {Bit, false, 0, 0, length}; }

std::string Type::text() const {
  switch (kind) {
  case Fixed:
    return std::string("fixed ") + (binary ? "bin(" : "dec(") +
           std::to_string(precision) +
           (scale ? "," + std::to_string(scale) : "") + ")";
  case Float:
    return std::string("float ") + (binary ? "bin(" : "dec(") +
           std::to_string(precision) + ")";
  case Character:
    return "char(" + (adjustable ? "*" : std::to_string(length)) + ")" +
           (varying ? " var" : "");
  case Bit:
    return "bit(" + std::to_string(length) + ")";
  case Entry:
    return "entry";
  }
  return "";
}

int plang::maxPrecision(Type::Kind kind, bool binary) {
  if (kind == Type::Fixed)
    return binary ? 31 : 15;
  return binary ? 53 : 16;
}

// CEIL(digits * 3.32) and CEIL(digits / 3.32), with the sign kept.
static int toBinaryDigits(int digits) {
  int value = (std::abs(digits) * 332 + 99) / 100;
  return digits < 0 ? -value : value;
}
static int toDecimalDigits(int digits) {
  int value = (std::abs(digits) * 100 + 331) / 332;
  return digits < 0 ? -value : value;
}

Type plang::converted(const Type &type, Type::Kind kind, bool binary) {
  if (type.kind == kind && type.binary == binary)
    return type;
  int precision = type.precision, scale = type.scale;
  if (type.binary != binary) {
    precision = binary ? toBinaryDigits(precision) : toDecimalDigits(precision);
    scale = binary ? toBinaryDigits(scale) : toDecimalDigits(scale);
    if (kind == Type::Fixed)
      ++precision;
  }
  precision = std::min(precision, maxPrecision(kind, binary));
  return kind == Type::Fixed ? Type::fixed(binary, precision, scale)
                             : Type::floating(binary, precision);
}

void plang::convertOperands(Type &left, Type &right) {
  bool binary = left.binary || right.binary;
  Type::Kind kind = left.kind == Type::Float || right.kind == Type::Float
                        ? Type::Float
                        : Type::Fixed;
  left = converted(left, kind, binary);
  right = converted(right, kind, binary);
}

static Type limited(const Type &like, int precision, int scale) {
  int most = maxPrecision(like.kind, like.binary);
  return Type::fixed(like.binary, std::min(precision, most), scale);
}

static Type longerFloat(const Type &left, const Type &right) {
  return Type::floating(left.binary, std::max(left.precision, right.precision));
}

static int integerDigits(const Type &type) {
  return type.precision - type.scale;
}

Type plang::sumType(const Type &left, const Type &right) {
  if (left.kind == Type::Float)
    return longerFloat(left, right);
  int scale = std::max(left.scale, right.scale);
  return limited(
      left, 1 + std::max(integerDigits(left), integerDigits(right)) + scale,
      scale);
}

Type plang::productType(const Type &left, const Type &right) {
  if (left.kind == Type::Float)
    return longerFloat(left, right);
  return limited(left, left.precision + right.precision + 1,
                 left.scale + right.scale);
}

Type plang::quotientType(const Type &left, const Type &right) {
  if (left.kind == Type::Float)
    return longerFloat(left, right);
  int precision = maxPrecision(Type::Fixed, left.binary);
  return Type::fixed(left.binary, precision,
                     precision - (integerDigits(left) + right.scale));
}

Type plang::modType(const Type &left, const Type &right) {
  if (left.kind == Type::Float)
    return longerFloat(left, right);
  int scale = std::max(left.scale, right.scale);
  return limited(left, integerDigits(right) + scale, scale);
}

Type plang::highestType(const Type &left, const Type &right) {
  if (left.kind == Type::Float)
    return longerFloat(left, right);
  int scale = std::max(left.scale, right.scale);
  return limited(
      left, std::max(integerDigits(left), integerDigits(right)) + scale, scale);
}

Type plang::characterType(const Type &type) {
  if (type.kind == Type::Character)
    return type;
  if (type.kind == Type::Fixed) {
    Type decimal = converted(type, Type::Fixed, false);
    int length = decimal.precision + 3;
    // Outside this range the value gets a scale factor, such as 12F+3.
    if (decimal.scale < 0 || decimal.scale > decimal.precision)
      length += std::to_string(std::abs(decimal.scale)).size();
    return Type::character(length);
  }
  if (type.kind == Type::Float)
    return Type::character(converted(type, Type::Float, false).precision + 6);
  return Type::character(type.length);
}
