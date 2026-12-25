# Reference results from PL/I (F)

The folder `reference` of a test holds what its program writes when IBM's PL/I (F)
compiles and runs it on MVS 3.8j. `expected` holds what Plang has to write. They
should be the same; the table below names every difference.

`scripts/check-reference.sh` compares the two. It needs no MVS, and fails if a
difference is missing in the table, or if the table names one that is gone.

## Differences

| Test | File | Reason |
|---|---|---|
| `display` | `console` | Open. `DISPLAY('')` shows nothing on MVS, not even an empty line. |
| `files-two` | `SECOND` | Open. The program ends with `PUT SKIP`. PL/I (F) also writes the line that this starts, so the file ends with an empty line. |
| `put-layout` | `sysprint` | Open. The same as in `files-two`. |
| `file-dd` | `all` | Not run on MVS: it tests paths on Linux. |
| `file-cannot-open` | `all` | Not run on MVS: it tests paths on Linux. |

`all` stands for a test without a reference.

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

The jobs and listings stay in `build/reference`. Do not commit them.

The programs are changed on the way to MVS, because PL/I (F) reads 80-column cards
and knows no lower case letters. Outside constants and comments everything becomes
upper case, each line moves one column to the right, and what lies beyond column 72
goes on in column 2 of the next card.

The output is changed on the way back:

- The first character of each printed line tells the printer how to move the paper.
  It becomes empty lines, or a form feed for a new page. The new page at the very
  start of a file is left out.
- Blanks at the end of a line are removed. PL/I (F) writes one after each list item,
  and fills short lines with blanks.
- `console` holds the messages of `DISPLAY` without the `+` that MVS puts first.
- A file that the program never opened is left out.
