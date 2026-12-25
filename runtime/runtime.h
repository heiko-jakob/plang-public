// The interface between compiled PL/I programs and libplang.
//
// The compiler calls these functions by name, so a change here needs the same
// change in lib/CodeGen. All integers are 64 bits wide: narrower ones would
// have to be extended differently on each processor.
#pragma once

#include <cstdint>

struct PlangPrintFile;

// One file of the program. The compiler creates it with only the name filled
// in; the runtime opens the file at its first use.
struct PlangFile {
  const char *name;      // the MVS name (ddname), at most 8 characters
  PlangPrintFile *print; // null until the file is open
};

extern "C" {
// The main procedure, provided by the compiled program.
extern void (*const plang_main)();

// DISPLAY: writes a message to CONSOLE, as a line of its own.
void plang_display(const char *text, int64_t length);

// PUT SKIP(lines).
void plang_put_skip(PlangFile *file, int64_t lines);

// PUT LIST with one character value.
void plang_put_list_char(PlangFile *file, const char *text, int64_t length);

// Writes a FIXED DECIMAL value, given without its point, as PL/I converts it to
// characters: at the right end of the text, with blanks before it.
void plang_fixed_text(char *text, int64_t length, int64_t value,
                      int64_t precision, int64_t scale);

// The same for a FLOAT DECIMAL value, with an exponent.
void plang_float_text(char *text, int64_t length, double value,
                      int64_t precision);

// Compares two texts. Blanks are added to the shorter one. The result is
// negative, zero or positive.
int64_t plang_compare(const char *left, int64_t leftLength, const char *right,
                      int64_t rightLength);

// INDEX: the place where a part first appears in a text, from 1, or 0.
int64_t plang_index(const char *text, int64_t length, const char *part,
                    int64_t partLength);

// GO TO out of a procedure: leaves all procedures up to the one with the given
// frame, which then asks for the frame and the label.
[[noreturn]] void plang_goto(void *frame, int64_t label);
void *plang_goto_frame();
int64_t plang_goto_label();

// STOP: ends the program.
[[noreturn]] void plang_stop();

// Raises a condition, such as ZERODIVIDE. Without ON-units, which are not
// supported yet, this ends the program. "where" is the source file and line, or
// null.
[[noreturn]] void plang_raise(const char *condition, const char *where);
}

// Ends all open files. Called when the program ends.
void plangCloseFiles();

// Reports an error of the running program and ends it. "reason" may be null.
[[noreturn]] void plangFail(const char *what, const char *name,
                            const char *path, const char *reason);
