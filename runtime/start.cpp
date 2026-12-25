// Start and end of a program.
#include "runtime.h"

#include <cstdio>
#include <cstdlib>

int main() {
  plang_main();
  plangCloseFiles();
  return 0;
}

void plang_stop() {
  plangCloseFiles();
  exit(0);
}

// Ends the program after an error, with the message already written.
[[noreturn]] static void fail() {
  static bool failing = false;
  if (!failing) {
    failing = true; // closing the files can fail too
    plangCloseFiles();
  }
  exit(1);
}

void plang_raise(const char *condition, const char *where) {
  if (where)
    fprintf(stderr, "plang: %s at %s\n", condition, where);
  else
    fprintf(stderr, "plang: %s\n", condition);
  fail();
}

void plangFail(const char *what, const char *name, const char *path,
               const char *reason) {
  fprintf(stderr, "plang: %s %s (%s)%s%s\n", what, name, path,
          reason ? ": " : "", reason ? reason : "");
  fail();
}
