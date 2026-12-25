# Programs that Plang cannot compile yet

Each folder holds a small program for one rule of PL/I (F), and in `reference`
what it writes on MVS. [`../run/REFERENCE.md`](../run/REFERENCE.md) explains how
the results were made, and how a program moves to `test/run`.

| Prefix | Content |
|---|---|
| `num-` | Arithmetic: attributes, precision, division, built-in functions. `num-float-` prints FLOAT values, whose last digits may differ |
| `conv-` | Conversions between numbers, characters and bits |
| `flow-` | `IF`, `DO`, `GO TO`, `STOP`, `RETURN`, comparisons |
| `str-` | Character and bit strings |
| `proc-` | Procedures, functions, blocks, scope of names |
| `ext-` | Several external procedures, `EXTERNAL` variables and files |
| `macro-` | `%INCLUDE` and the preprocessor |
| `agg-` | Arrays and structures, `DEFINED` |
| `mem-` | `BASED`, `CONTROLLED` and `AREA` storage |
| `pic-` | Pictures |
| `io-` | Stream and record files, formats, pages |
| `on-` | Conditions and ON-units |
| `end-` | Programs that end with an error or a return code |
| `task-` | Tasks and events |
| `lex-` | The 48-character set |
| `demo-` | Small complete programs |

## Where PL/I (F) does something unexpected

- `flow-if-empty-bits`: the constant `''B` counts as true in `IF`, but a variable
  with the same value counts as false.
- `on-conversion`: setting `ONCHAR` also changes the variable that was converted.
- `proc-recursive`: `DOWN` needs its `ENTRY` declaration. Without it, `N - 1` is
  passed with another precision than the parameter has, and the program crashes.
  The compiler gives no warning, and the procedure reads the bytes of the argument
  as if they had the type of the parameter.
- `proc-star-length`: a parameter `CHARACTER(*)` gets the maximum length of a
  varying text, not its current length. The text is filled with blanks.
- `mem-list`: uses `FIXED BINARY(31)`, because `PUT LIST` of a `FIXED BINARY(15)`
  crashes if the value is at the very end of the allocated storage. `ext-controlled`
  avoids it in the same way.
- `end-zerodivide`, `on-error-function`: the messages of the library contain
  offsets in the machine code, so Plang cannot write exactly the same.

## Not covered yet

- Files for teleprocessing, and `REGIONAL(2)` files
- `DISPLAY` with `REPLY`, because it needs an operator
- The condition `TRANSMIT`, because it needs a broken device
