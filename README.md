# Plang

A PL/I compiler for Linux on x86_64, arm64 and s390x, built on LLVM.

Plang starts with the language of IBM's PL/I (F) compiler. The first milestone
is a Hello World program.

## Building

Plang needs Clang and LLVM 23, CMake and Ninja, and the GCC cross-compilers for
arm64 and s390x. The image `build-linux-x86_64` from `another repository` has them.

```
scripts/build.sh          # the compiler and libplang, in build/
scripts/build-tests.sh    # the test programs, for all three targets
build/run-tests/run-tests.sh x86_64
```

To build libplang for fewer targets, set `PLANG_TARGETS`, for example
`cmake -S . -B build -DPLANG_TARGETS=x86_64`.

## Folders

| Folder | Content |
|---|---|
| `runtime/` | libplang, the library every compiled program is linked with |
| `test/run/` | Programs that are run on all three targets |
| `scripts/` | Everyday commands |

## Where output goes

| MVS name | On Linux |
|---|---|
| CONSOLE | Standard error |
| SYSPRINT | Standard output |
| Any other file, such as OUTFILE | A file of that name in the current directory |

A variable named `DD_` and the file name chooses another path, like a DD
statement on MVS: `DD_OUTFILE=/tmp/hello.txt ./hello`. This works for SYSPRINT
too. An existing file is replaced.

## Licence

Apache 2.0 with the LLVM exceptions, see `LICENSE`.
