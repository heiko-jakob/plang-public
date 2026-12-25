// The types of values, and the rules of PL/I (F) for the types of results. They
// are from the manual GC28-8201, part II, section F.
#pragma once

#include <string>

namespace plang {

struct Type {
  enum Kind {
    Fixed,
    Float,
    Character,
    Bit,
    Entry, // a procedure that is passed as an argument
  };
  Kind kind = Fixed;
  bool binary = false;  // the base of Fixed and Float
  int precision = 0;    // digits of Fixed and Float, in their base
  int scale = 0;        // digits of Fixed behind the point, can be negative
  int length = 0;       // of Character and Bit, the highest one if it varies
  bool varying = false; // Character with a length that can change
  // Character of a variable whose length, or highest length, is calculated when
  // the program runs. "length" is then the highest one there is.
  bool adjustable = false;

  // PL/I (F) has no longer strings.
  static constexpr int maxLength = 32767;

  static Type fixed(bool binary, int precision, int scale = 0);
  static Type floating(bool binary, int precision);
  static Type character(int length, bool varying = false);
  static Type bit(int length);

  bool isArithmetic() const { return kind == Fixed || kind == Float; }
  bool isInteger() const { return kind == Fixed && scale == 0; }
  // Float values up to 6 decimal or 21 binary digits are short, as in F.
  bool isShortFloat() const { return precision <= (binary ? 21 : 6); }
  bool operator==(const Type &) const = default;
  std::string text() const;
};

// The most digits PL/I (F) allows for the kind and base of a type.
int maxPrecision(Type::Kind kind, bool binary);

// The type a value gets when it is converted to another base or to Float. The
// type itself, if nothing changes.
Type converted(const Type &type, Type::Kind kind, bool binary);

// The common base and scale of two operands, each with its own precision.
void convertOperands(Type &left, Type &right);

// The type of a result. The operands have a common base and scale.
Type sumType(const Type &left, const Type &right);
Type productType(const Type &left, const Type &right);
Type quotientType(const Type &left, const Type &right);
Type modType(const Type &left, const Type &right);
Type highestType(const Type &left, const Type &right); // of MIN and MAX

// The type of a value that is converted to characters, as by PUT LIST.
Type characterType(const Type &type);

} // namespace plang
