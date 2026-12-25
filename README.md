# Plang

A PL/I compiler for Linux on x86_64, arm64, ppc64le, riscv64 and s390x, built on
LLVM.

Plang starts with the language of IBM's PL/I (F) compiler. The core language
works: numbers, texts, decisions, loops, procedures and `%INCLUDE`.

```
fact: proc options(main);
        dcl n fixed binary;
        do n = 1 to 10;
          put skip list('Factorial of', n, f(n));
        end;
  f: proc(k) returns(fixed binary(31)) recursive;
        dcl k fixed binary;
        if k <= 1 then return(1);
        return(k * f(k - 1));
      end f;
end fact;
```

`test/run/demo-calculator` is a larger example.

## Building

Plang needs Clang and LLVM 23, CMake and Ninja, and the GCC cross-compilers for
arm64, ppc64le, riscv64 and s390x. On Debian 13, `scripts/install-tools.sh`
installs them.

```
scripts/build.sh          # the compiler and libplang, in build/
lit -v test/compiler      # the compiler tests
scripts/build-tests.sh    # the test programs, for all five targets
build/run-tests/run-tests.sh x86_64
scripts/check-reference.sh   # expected results against those of PL/I (F)
scripts/format.sh         # formats the C++ code, in the style of LLVM
```

To build libplang for fewer targets, set `PLANG_TARGETS`, for example
`cmake -S . -B build -DPLANG_TARGETS=x86_64`.

## Using

```
build/bin/plang fact.pli -o fact
./fact
```

`--target=aarch64-linux-gnu`, `--target=powerpc64le-linux-gnu`,
`--target=riscv64-linux-gnu` and `--target=s390x-linux-gnu` compile for
another processor. ppc64le means POWER8 and later. `plang --help` lists all options.

Plang creates the object file itself and calls `clang` to link it.
`--linker=gcc` uses GCC instead, so Clang is not required. For another processor,
name the GCC that belongs to it: `--linker=s390x-linux-gnu-gcc`.

`%INCLUDE HEADER;` inserts the text of `HEADER.inc` or `HEADER.pli`, also with a
name in lower case. Plang looks next to the source file and in the folders given
with `-I`. `%INCLUDE LIB(HEADER);` looks in the folder that the variable `DD_LIB`
names, like a DD statement on MVS:
`DD_LIB=/usr/share/mylib plang program.pli`.

## Supported PL/I

One main procedure, which can contain inner procedures and blocks, with these
statements:

| Statement | Notes |
|---|---|
| `name, name, ... = value;` | Assigns a value to one or more variables |
| `DECLARE name attributes;` | Variables and print files, see below. `DCL` is the short form |
| `DISPLAY(value);` | At most 126 characters, and nothing for an empty text, as in PL/I (F) |
| `IF condition THEN ... ELSE ...` | A condition is a comparison or a number, which is true from 1 or -1 on |
| `DO; ... END;` | Every form of PL/I (F): `WHILE`, `TO`, `BY`, and several specifications, such as `DO I = 1, 5 TO 9 BY 2;`. `END label;` closes everything inside that group too |
| `GO TO label;` | To any place that is known here, also out of blocks and procedures, but not into a loop |
| `BEGIN; ... END;` | A block with its own names |
| `name: PROCEDURE(parameters) RETURNS(attributes); ... END name;` | An inner procedure or function. `RECURSIVE` is accepted, but not needed |
| `CALL name(arguments);` | An argument of the right type is passed by reference. Otherwise the parameter gets a converted copy |
| `SUBSTR(name, start, length) = value;` | Changes a part of a text |
| `PUT FILE(name) SKIP(n) LIST(value, ...);` | Writes to a file, or to SYSPRINT without `FILE`. `SKIP` or `LIST` can be left out |
| `RETURN;`, `RETURN(value);` | Ends the procedure, or the program |
| `STOP;` | Ends the program with exit code 0 |

| Attributes | Notes |
|---|---|
| `FIXED BINARY(p,q)` | Up to 31 binary digits, `q` of them behind the point |
| `FLOAT DECIMAL(p)`, `FLOAT BINARY(p)` | Up to 16 decimal or 53 binary digits |
| `CHARACTER(n)`, `CHARACTER(n) VARYING` | Texts of up to 32767 characters, with a fixed or a changing length |
| `CHARACTER(expression)`, `CHARACTER(*)` | A length calculated when the block starts, and the length of the argument for a parameter |
| `STATIC` | The variable keeps its value between calls |
| `ENTRY(attributes, ...) RETURNS(attributes)` | A parameter that stands for a procedure. Inner procedures need no declaration |
| `INITIAL(constant)` | The first value of a variable |
| `FILE STREAM OUTPUT PRINT` | A print file |

- **Calculations:** `+ - * / **`, `ABS`, `MAX`, `MIN`, `MOD` and `SIGN`. The type
  and precision of each result follow the PL/I (F) manual. `plang -dump-typed`
  shows them.
- **Comparisons:** `= ^= < <= > >= ^< ^>`, combined with `&`, `|` and `^`. The sign
  for "not" can also be `¬` or `~`. The result is a bit, `'1'B` or `'0'B`. Longer
  bit strings and bit variables are not supported yet.
- **Texts:** `||`, `SUBSTR`, `LENGTH`, `INDEX`, comparisons, and `(3)'AB'` for
  `'ABABAB'`. Numbers become texts where one is needed, but not the other way
  round yet. Texts are compared in ASCII order: digits come before letters, and
  capital letters before small ones. EBCDIC has the opposite order.
- **Constants** such as `2.5` are `FIXED DECIMAL`, as always in PL/I. Variables of
  that type are not supported yet.
- **Names without `DECLARE`** are `FIXED BINARY(15)` if they start with I to N, and
  `FLOAT DECIMAL(6)` otherwise. Plang warns about them.
- **Errors** such as a division by zero end the program with a message on CONSOLE
  and exit code 1.

`PUT` follows the layout rules of PL/I (F): lines of 120 characters, and list
items at positions 1, 25, 49, 73 and 97. `SKIP` ends the current line, so a
program that starts with it writes an empty line first, and one that ends with it
leaves an empty line at the end. Pages are not supported yet.

Everything else is reported as not supported yet, such as `FIXED DECIMAL`
variables, arrays, structures, `ON`, `GET`, and procedures in other files.

## Comparing with PL/I (F)

The original compiler still runs, on MVS 3.8j in an emulator.
What it writes for the test programs is stored next to what Plang has to write.
[`test/run/REFERENCE.md`](test/run/REFERENCE.md) lists the differences.

`test/pending` holds programs for the parts of PL/I (F) that Plang cannot compile
yet, with the results of the original compiler.

## Folders

| Folder | Content |
|---|---|
| `tools/plang/` | The `plang` command |
| `lib/Basic/` | Source positions, messages |
| `lib/Syntax/` | Lexer, parser and syntax tree |
| `lib/Sema/` | Checks, and the typed tree |
| `lib/CodeGen/` | LLVM IR and object files |
| `lib/Driver/` | Runs the stages, calls the linker |
| `runtime/` | libplang, the library every compiled program is linked with |
| `cmake/` | How libplang is built, with a toolchain file for each target |
| `test/compiler/` | Trees, LLVM IR and error messages |
| `test/run/` | Programs that are run on all five targets |
| `test/pending/` | Programs for later, not part of the automatic tests |
| `test/rejected/` | Programs with a mistake, and the errors PL/I (F) finds |
| `scripts/` | Everyday commands |

## Where output goes

| MVS name | On Linux |
|---|---|
| CONSOLE | Standard error |
| SYSPRINT | Standard output |
| Any other file, such as OUTFILE | A file of that name in the current directory |

A variable named `DD_` and the file name chooses another path, like a DD
statement on MVS: `DD_OUTFILE=/tmp/hello.txt ./hello`. This works for SYSPRINT
too. An existing file is replaced. As on MVS, only the first 8 characters of a
file name count here: the file `CUSTOMERLIST` uses `DD_CUSTOMER`.

## Licence

Apache 2.0 with the LLVM exceptions, see `LICENSE`.
