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
| `macro-` | `%INCLUDE` and the preprocessor |
| `agg-` | Arrays and structures, `DEFINED` |
| `mem-` | `BASED`, `CONTROLLED` and `AREA` storage |
| `pic-` | Pictures |
| `io-` | Stream and record files, formats, pages |
| `on-` | Conditions and ON-units |
| `end-` | Programs that end with an error or a return code |
| `demo-` | Small complete programs |

## Where PL/I (F) does something unexpected

- `flow-if-empty-bits`: the constant `''B` counts as true in `IF`, but a variable
  with the same value counts as false.
- `on-conversion`: setting `ONCHAR` also changes the variable that was converted.
- `proc-recursive`: `DOWN` needs its `ENTRY` declaration. Without it, `N - 1` is
  passed with another precision than the parameter has, and the program crashes.
- `mem-list`: uses `FIXED BINARY(31)`, because `PUT LIST` of a `FIXED BINARY(15)`
  crashes if the value is at the very end of the allocated storage.
- `end-zerodivide`, `on-error-function`: the messages of the library contain
  offsets in the machine code, so Plang cannot write exactly the same.

## Not covered yet

- Tasks: `TASK`, `EVENT`, `WAIT`, `PRIORITY`
- `INDEXED` and `REGIONAL` files, `KEY` and other direct access, `TELEPROCESSING`
- Several external procedures in one program, `EXTERNAL` variables
- Sterling pictures and constants, the 48-character set
- `DISPLAY` with `REPLY`
- The conditions `TRANSMIT`, `RECORD` and `KEY`
- Programs that the compiler has to reject
