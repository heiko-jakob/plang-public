# Reference results from PL/I (F)

The folder `reference` of a test holds what its program writes when IBM's PL/I (F)
compiles and runs it on MVS 3.8j. `expected` holds what Plang has to write. They
should be the same; the table below names every difference.

Programs that Plang cannot compile yet are in `test/pending`. They have a `reference`
but no `expected`, and the automatic tests leave them out. When Plang learns what a
program needs, move its folder to `test/run` and add `expected`.

Programs that PL/I (F) must not accept are in `test/rejected`, see the README there.

`scripts/check-reference.sh` compares the two. It needs no MVS, and fails if a
difference is missing in the table, or if the table names one that is gone.

## Differences

| Test | File | Reason |
|---|---|---|
| `file-dd` | `all` | Not run on MVS: it tests paths on Linux. |
| `file-cannot-open` | `all` | Not run on MVS: it tests paths on Linux. |
| `end-fixedoverflow` | `all` | Not run on MVS: only the message matters, and PL/I (F) has its own, see `end-zerodivide`. |
| `end-stop` | `all` | Not run on MVS: see `flow-stop`. |
| `flow-stop` | `exit` | `STOP` gives the return code 1000, which does not fit into an exit code on Linux. Plang gives 0. |
| `str-out-of-range` | `all` | Not run on MVS: the result is not defined there. |
| `end-zerodivide` | `sysprint` | PL/I (F) writes the message to SYSPRINT, with a place in the machine code. Plang writes it to CONSOLE, with the line of the source file. |
| `end-zerodivide` | `console` | As above. |
| `end-zerodivide` | `exit` | The return code 2000 does not fit into an exit code on Linux, where an error gives 1. |
| `num-float-decimal` | `sysprint` | Floating-point formats differ: 1E10 is 9.99999E+09 on MVS, and 1.5E-10 is 1.49999E-10. |

`all` stands for a test without a reference.

## Details the manual leaves open

Plang follows PL/I (F) where the manual GC28-8201-2 has no clear rule:

- A blank follows each list item. If the item fills its line, the blank starts the
  next line, so the item after it stands at position 25 there. The test
  `put-full-line` shows this. Plang does not write the blank at the end of a line.
- The current line is always written when a file is closed, even if it is empty. So
  a program that ends with `PUT SKIP` leaves an empty line at the end.

In two points PL/I (F) does not do what the manual says, and Plang follows PL/I (F):

- `DISPLAY` shows up to 126 characters. The manual says 72 (page 364).
- `DISPLAY('')` shows nothing and the program goes on. The manual lists the ON-code
  1005 for it (page 311), so it should raise ERROR.

## Where Plang accepts more than PL/I (F)

- An argument with another type than the parameter, without an `ENTRY` declaration:
  PL/I (F) gives no warning and reads the wrong bytes. Plang converts a copy.
- The name of a function as an argument of a built-in function, as in
  `INDEX(DIGITS, NEXT)`: PL/I (F) takes it for the procedure itself and rejects it
  with IEM0807I. Plang calls the function.

## How the results were made

| | |
|---|---|
| System | MVS 3.8j, TK5 Update 6, in the image `reference-mvs-s370` of `another repository` |
| Compiler | OS/360 PL/I COMPILER (F), version 5.5, with the procedure `PL1LFCLG` |
| Options | EBCDIC, CHAR60, NOMACRO, SOURCE2, NOMACDCK, COMP, SOURCE, NOATR, NOXREF, NOEXTREF, NOLIST, LOAD, NODECK, FLAGW, NOSTMT, SIZE=0792192, LINECNT=050, OPT=01, SORMGIN=(002,072), NOEXTDIC, NONEST, OPLIST, SYNCHKT |
| Print files | RECFM=VA, LRECL=125, BLKSIZE=129, chosen by PL/I (F) |

To record again, on a machine with access to the cluster:

```
scripts/record-reference.sh            # all tests
scripts/record-reference.sh put hello  # some tests
```

Besides `program.pli`, a test can hold `sysin`, the input for `GET`, and
`include/NAME.pli`, the texts for `%INCLUDE`. `external/NAME.pli` are more external
procedures, compiled separately and linked with the program, and `options` holds
compiler options.

Files have to be declared with `FILE STREAM` or `FILE RECORD`, in this order, so that
the script finds them. The keys of `INDEXED` and `REGIONAL(3)` files have 5
characters. These files, and those with `REGIONAL(1)`, are not printed, so the program
has to read them itself.

The jobs and listings stay in `build/reference`. Do not commit them.

The programs are changed on the way to MVS, because PL/I (F) reads 80-column cards
and knows no lower case letters. Outside constants and comments everything becomes
upper case, each line moves one column to the right, and what lies beyond column 72
goes on in column 2 of the next card.

The output is changed on the way back:

- The first character of each printed line tells the printer how to move the paper.
  It becomes empty lines, or a form feed for a new page. The new page at the very
  start of a file is left out. `SKIP(0)`, which prints over the same line, becomes a
  carriage return.
- Blanks at the end of a line are removed. PL/I (F) writes one after each list item,
  and fills short lines with blanks.
- `console` holds the messages of `DISPLAY` without the `+` that MVS puts first.
- A file that the program never opened is left out.
- `exit` holds the return code of the program, if it is not 0. PL/I (F) adds 1000
  for `STOP` and 2000 for an error, which does not fit into an exit code on Linux.
