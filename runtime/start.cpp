// Start and end of a program.
#include "runtime.h"

#include <cstdio>
#include <cstdlib>

int main() {
  plang_main();
  plangCloseFiles();
  return 0;
}

void plangFail(const char *what, const char *name, const char *path,
               const char *reason) {
  static bool failing = false;
  if (!failing) {
    failing = true; // closing the files can fail too
    fprintf(stderr, "plang: %s %s (%s)%s%s\n", what, name, path,
            reason ? ": " : "", reason ? reason : "");
    plangCloseFiles();
  }
  exit(1);
}
