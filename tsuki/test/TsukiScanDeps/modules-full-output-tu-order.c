// This test checks that ordering of TUs in the input CDB is preserved in the full output.

// RUN: rm -rf %t
// RUN: split-file %s %t

//--- cdb.json.template
[
  {
    "directory": "DIR",
    "file": "DIR/tu.c",
    "command": "tsuki -fmodules -fmodules-cache-path=DIR/cache -c DIR/tu.c -DONE -o DIR/tu1.o"
  },
  {
    "directory": "DIR",
    "file": "DIR/tu.c",
    "command": "tsuki -fmodules -fmodules-cache-path=DIR/cache -c DIR/tu.c -DTWO -o DIR/tu2.o"
  }
]

//--- tu.c

// RUN: sed "s|DIR|%/t|g" %t/cdb.json.template > %t/cdb.json
// RUN: tsuki-scan-deps -compilation-database %t/cdb.json -format experimental-full > %t/result.json
// RUN: cat %t/result.json | sed 's:\\\\\?:/:g' \
// RUN:   | %scan-deps-filter --fields=modules,tsuki-context-hash,tsuki-module-deps,command-line,file-deps,input-file \
// RUN:   | FileCheck -DPREFIX=%/t %s

// CHECK:      {
// CHECK-NEXT:   "modules": [],
// CHECK-NEXT:   "translation-units": [
// CHECK-NEXT:     {
// CHECK-NEXT:       "commands": [
// CHECK-NEXT:         {
// CHECK-NEXT:           "tsuki-context-hash": "{{.*}}",
// CHECK-NEXT:           "tsuki-module-deps": [],
// CHECK-NEXT:           "command-line": [
// CHECK:                  "-D"
// CHECK-NEXT:             "ONE"
// CHECK:                ],
// CHECK:                "file-deps": [
// CHECK-NEXT:             "[[PREFIX]]/tu.c"
// CHECK-NEXT:           ],
// CHECK-NEXT:           "input-file": "[[PREFIX]]/tu.c"
// CHECK-NEXT:         }
// CHECK:            ]
// CHECK:          },
// CHECK-NEXT:     {
// CHECK-NEXT:       "commands": [
// CHECK-NEXT:         {
// CHECK-NEXT:           "tsuki-context-hash": "{{.*}}",
// CHECK-NEXT:           "tsuki-module-deps": [],
// CHECK-NEXT:           "command-line": [
// CHECK:                  "-D"
// CHECK-NEXT:             "TWO"
// CHECK:                ],
// CHECK:                "file-deps": [
// CHECK-NEXT:             "[[PREFIX]]/tu.c"
// CHECK-NEXT:           ],
// CHECK-NEXT:           "input-file": "[[PREFIX]]/tu.c"
// CHECK:              }
// CHECK:            ]
// CHECK:          }
// CHECK:        ]
// CHECK:      }
