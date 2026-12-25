// GO TO out of a procedure. This uses the same mechanism as exceptions in C++,
// which comes with Clang and GCC: every procedure that has such a label is
// entered at its landing pad, and decides there whether it is the target.
#include "runtime.h"

#include <cstdio>
#include <cstdlib>
#include <unwind.h>

static _Unwind_Exception unwinding;
static void *targetFrame;
static int64_t targetLabel;

// Called for each procedure that is left, and at the end of all.
static _Unwind_Reason_Code atProcedure(int, _Unwind_Action actions,
                                       _Unwind_Exception_Class,
                                       _Unwind_Exception *, _Unwind_Context *,
                                       void *) {
  if (actions & _UA_END_OF_STACK)
    plang_raise("GO TO into a procedure that has ended", nullptr);
  return _URC_NO_REASON;
}

void plang_goto(void *frame, int64_t label) {
  targetFrame = frame;
  targetLabel = label;
  unwinding = {};
  _Unwind_ForcedUnwind(&unwinding, atProcedure, nullptr);
  // Only if the program has no unwind tables.
  plang_raise("GO TO out of a procedure failed", nullptr);
}

void *plang_goto_frame() { return targetFrame; }

int64_t plang_goto_label() { return targetLabel; }
