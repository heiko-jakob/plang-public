// Text comparison and search.
#include "runtime.h"

#include <cstring>

int64_t plang_compare(const char *left, int64_t leftLength, const char *right,
                      int64_t rightLength) {
  int64_t common = leftLength < rightLength ? leftLength : rightLength;
  if (int result = memcmp(left, right, common))
    return result;
  for (int64_t i = common; i < leftLength; ++i)
    if (left[i] != ' ')
      return static_cast<unsigned char>(left[i]) - ' ';
  for (int64_t i = common; i < rightLength; ++i)
    if (right[i] != ' ')
      return ' ' - static_cast<unsigned char>(right[i]);
  return 0;
}

int64_t plang_index(const char *text, int64_t length, const char *part,
                    int64_t partLength) {
  if (partLength == 0)
    return 0;
  for (int64_t i = 0; i + partLength <= length; ++i)
    if (memcmp(text + i, part, partLength) == 0)
      return i + 1;
  return 0;
}
