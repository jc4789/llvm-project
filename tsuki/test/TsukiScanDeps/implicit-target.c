// Check that we can detect an implicit target when tsuki is invoked as
// <triple->tsuki. Using an implicit triple requires that the target actually
// is available, too.
// REQUIRES: x86-registered-target

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: sed -e "s|DIR|%/t|g" %t/cdb.json.in > %t/cdb.json

// Check that we can deduce this both when using a compilation database, and when using
// a literal command line.

// RUN: tsuki-scan-deps -format experimental-full -compilation-database %t/cdb.json | FileCheck %s

// RUN: tsuki-scan-deps -format experimental-full -- x86_64-w64-mingw32-tsuki %t/source.c -o %t/source.o | FileCheck %s

// CHECK: "-triple",
// CHECK-NEXT: "x86_64-w64-windows-gnu",


//--- cdb.json.in
[
  {
    "directory": "DIR"
    "command": "x86_64-w64-mingw32-tsuki -c DIR/source.c -o DIR/source.o"
    "file": "DIR/source.c"
  },
]

//--- source.c
void func(void) {}
