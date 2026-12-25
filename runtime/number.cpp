// Numbers as text. The rules are in the PL/I (F) manual GC28-8201, part II,
// section F, "Arithmetic to Character-string".
#include "runtime.h"

#include <cstdio>
#include <cstring>

// Puts a number at the right end of the text. If it is too long, which only
// happens after an error in the program, the first digits are lost.
static void alignRight(char *text, int64_t length, const char *number,
                       int64_t size) {
  if (size > length) {
    number += size - length;
    size = length;
  }
  memset(text, ' ', length - size);
  memcpy(text + length - size, number, size);
}

void plang_fixed_text(char *text, int64_t length, int64_t value,
                      int64_t precision, int64_t scale) {
  char number[64], digits[24];
  const char *sign = value < 0 ? "-" : "";
  unsigned long long size = value < 0 ? -static_cast<unsigned long long>(value)
                                      : static_cast<unsigned long long>(value);
  if (scale == 0) {
    snprintf(number, sizeof number, "%s%llu", sign, size);
  } else if (scale > 0 && scale <= precision) {
    // At least one digit stands before the point.
    snprintf(digits, sizeof digits, "%0*llu", static_cast<int>(scale + 1),
             size);
    int before = static_cast<int>(strlen(digits) - scale);
    snprintf(number, sizeof number, "%s%.*s.%s", sign, before, digits,
             digits + before);
  } else {
    snprintf(number, sizeof number, "%s%lluF%+lld", sign, size,
             -static_cast<long long>(scale));
  }
  alignRight(text, length, number, strlen(number));
}

void plang_float_text(char *text, int64_t length, double value,
                      int64_t precision) {
  char number[64];
  int size;
  // An exponent of three digits takes the place of a digit behind the point.
  int behind = static_cast<int>(precision) - 1;
  do
    size = snprintf(number, sizeof number, "%.*E", behind--, value);
  while (size > length && behind >= 0);
  alignRight(text, length, number, size);
}
