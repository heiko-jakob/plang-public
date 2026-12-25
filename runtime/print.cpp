// Print files: SYSPRINT and files with the PRINT attribute.
//
// The rules are those of the PL/I (F) manual C28-8201: lines of 120 characters,
// list items at fixed tab positions, and a value that does not fit continues on
// the next line. A blank follows each item. Where the manual leaves details
// open, they follow what PL/I (F) does, see test/run/REFERENCE.md. Pages are
// not supported yet.
#include "runtime.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static constexpr int lineSize = 120;

// Tab positions, counted from 0. The manual counts from 1 and also names 121,
// which is beyond the end of a standard line.
static constexpr int tabs[] = {0, 24, 48, 72, 96};

struct PlangPrintFile {
  FILE *stream;
  const char *name;
  const char *path;
  PlangPrintFile *next; // all open files form a list
  int column;           // where the next character goes
  bool blankLast;       // the line ends with the blank that follows an item
  char line[lineSize + 1];
};

static PlangPrintFile *openFiles = nullptr;

static void checkWritten(PlangPrintFile *file, bool ok) {
  if (!ok)
    plangFail("cannot write file", file->name, file->path, strerror(errno));
}

// Lines are written whole, without the blank after the last item. SYSPRINT is
// flushed after each one, so that messages on CONSOLE do not appear in the
// middle of a line.
static void endLine(PlangPrintFile *file) {
  if (file->blankLast)
    --file->column;
  file->line[file->column] = '\n';
  size_t length = file->column + 1;
  file->column = 0;
  file->blankLast = false;
  checkWritten(file, fwrite(file->line, 1, length, file->stream) == length);
  if (file->stream == stdout)
    checkWritten(file, fflush(stdout) == 0);
}

// The variable DD_NAME gives the path of a file, like a DD statement on MVS.
// Without it, SYSPRINT is standard output, and any other file has its own name
// in the current directory.
static PlangPrintFile *openFile(PlangFile *file) {
  if (file->print)
    return file->print;

  char variable[3 + 8 + 1];
  snprintf(variable, sizeof variable, "DD_%s", file->name);
  const char *path = getenv(variable);
  FILE *stream;
  if (path && *path) {
    stream = fopen(path, "w");
  } else if (strcmp(file->name, "SYSPRINT") == 0) {
    path = "standard output";
    stream = stdout;
  } else {
    path = file->name;
    stream = fopen(path, "w");
  }
  if (!stream)
    plangFail("cannot open file", file->name, path, strerror(errno));

  auto *print = static_cast<PlangPrintFile *>(malloc(sizeof(PlangPrintFile)));
  if (!print)
    plangFail("cannot open file", file->name, path, "out of memory");
  print->stream = stream;
  print->name = file->name;
  print->path = path;
  print->next = openFiles;
  print->column = 0;
  print->blankLast = false;
  openFiles = print;
  file->print = print;
  return print;
}

void plang_put_skip(PlangFile *file, int64_t lines) {
  PlangPrintFile *print = openFile(file);
  if (lines <= 0)
    plangFail("cannot write file", print->name, print->path,
              "SKIP(0) is not supported yet");
  for (; lines > 0; --lines)
    endLine(print);
}

static void putText(PlangPrintFile *print, const char *text, int64_t length) {
  while (length > 0) {
    if (print->column == lineSize)
      endLine(print);
    int64_t part = lineSize - print->column;
    if (part > length)
      part = length;
    memcpy(print->line + print->column, text, part);
    print->column += static_cast<int>(part);
    print->blankLast = false;
    text += part;
    length -= part;
  }
}

void plang_put_list_char(PlangFile *file, const char *text, int64_t length) {
  PlangPrintFile *print = openFile(file);

  // Move to the next tab position, unless the line is at one already.
  int target = lineSize;
  for (int tab : tabs)
    if (tab >= print->column) {
      target = tab;
      break;
    }
  if (target == lineSize) {
    endLine(print);
  } else if (target > print->column) {
    memset(print->line + print->column, ' ', target - print->column);
    print->column = target;
    print->blankLast = false;
  }

  // After an item that fills the line, the blank starts the next line. The item
  // after it then stands at the second tab position there.
  putText(print, text, length);
  putText(print, " ", 1);
  print->blankLast = true;
}

void plangCloseFiles() {
  while (PlangPrintFile *print = openFiles) {
    openFiles = print->next;
    endLine(print); // the current line counts, even if it is empty
    // fclose reports errors of writes that were still waiting in memory.
    checkWritten(print, print->stream == stdout ? fflush(stdout) == 0
                                                : fclose(print->stream) == 0);
    free(print);
  }
}
