# Programs that PL/I (F) rejects

Each program holds one mistake. `reference/messages` lists what the compiler found,
one message per line: severity, message number and statement. The severities are
`error`, `severe` and `terminal`. Warnings are left out, and so are the texts of the
messages, because we do not copy compiler listings.

PL/I (F) often repairs a mistake and goes on, so one mistake can give several
messages. Plang has to reject these programs too, but in its own words. When it
does, add the program to `test/compiler`.

| Prefix | Content |
|---|---|
| `syntax-` | Mistakes in the form of a statement |
| `declare-` | Declarations |
| `name-` | Names and labels that are missing, doubled or ambiguous |
| `type-` | Operands and assignments that do not fit |
| `call-` | Calls |
| `io-`, `on-` | Input and output, conditions |
| `later-` | Statements that only later compilers know |

`scripts/record-reference.sh` records these programs like the others. It fails for
a program that PL/I (F) accepts.

## Mistakes that PL/I (F) does not reject

- A call with too many arguments: only a warning, IEM0791I.
- A procedure that calls itself without `RECURSIVE`: no message, and it runs.
- `RETURN` with a value in the main procedure: no message, the value is ignored.
- `WRITE` to a file declared as `STREAM PRINT`: no message, but the program ends
  with an error at run time.
