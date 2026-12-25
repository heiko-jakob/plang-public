// Calls libplang the way a compiled PL/I program does.
#include "runtime.h"

#include <cstring>

static PlangFile sysprint = {"SYSPRINT", nullptr};
static PlangFile outfile = {"OUTFILE", nullptr};

static void put(PlangFile *file, const char *text) {
  plang_put_list_char(file, text, strlen(text));
}

static void hello() {
  plang_display("Hello CONSOLE!", 14);
  plang_put_skip(&sysprint, 1);
  put(&sysprint, "Hello SYSPRINT!");
  plang_put_skip(&outfile, 1);
  put(&outfile, "Hello FILE!");
}

extern "C" void (*const plang_main)() = hello;
