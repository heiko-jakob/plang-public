// CONSOLE: messages to the operator. On Linux it is standard error.
#include "runtime.h"

#include <cstdio>

// PL/I (F) shows at most 126 characters (manual C28-8201, DISPLAY statement).
static constexpr int64_t maxMessage = 126;

void plang_display(const char *text, int64_t length) {
  if (length > maxMessage)
    length = maxMessage;
  // One call, so that the message stays in one piece.
  fprintf(stderr, "%.*s\n", static_cast<int>(length), text);
}
