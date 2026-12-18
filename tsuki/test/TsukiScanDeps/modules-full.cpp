// RUN: rm -rf %t.dir
// RUN: rm -rf %t.cdb
// RUN: mkdir -p %t.dir
// RUN: cp %s %t.dir/modules_cdb_input.cpp
// RUN: cp %s %t.dir/modules_cdb_input2.cpp
// RUN: mkdir %t.dir/Inputs
// RUN: cp %S/Inputs/header.h %t.dir/Inputs/header.h
// RUN: cp %S/Inputs/header2.h %t.dir/Inputs/header2.h
// RUN: cp %S/Inputs/module.modulemap %t.dir/Inputs/module.modulemap
// RUN: sed -e "s|DIR|%/t.dir|g" %S/Inputs/modules_cdb.json > %t.cdb
// RUN: sed -e "s|DIR|%/t.dir|g" %S/Inputs/modules_cdb_tsukicl.json > %t_tsukicl.cdb
//
// RUN: tsuki-scan-deps -compilation-database %t.cdb -j 4 -format experimental-full \
// RUN:   -mode preprocess-dependency-directives > %t.result
// RUN: cat %t.result | sed 's:\\\\\?:/:g' \
// RUN:   | %scan-deps-filter --fields=tsuki-module-deps,tsuki-modulemap-file,command-line,context-hash,file-deps,link-libraries,name,tsuki-context-hash,executable,input-file \
// RUN:   | FileCheck -DPREFIX=%/t.dir %s
//
// RUN: tsuki-scan-deps -compilation-database %t_tsukicl.cdb -j 4 -format experimental-full \
// RUN:   -mode preprocess-dependency-directives > %t_tsukicl.result
// RUN: cat %t_tsukicl.result | sed 's:\\\\\?:/:g' \
// RUN:   | %scan-deps-filter --fields=tsuki-module-deps,tsuki-modulemap-file,command-line,context-hash,file-deps,link-libraries,name,tsuki-context-hash,executable,input-file \
// RUN:   | FileCheck -DPREFIX=%/t.dir %s

#include "header.h"

// CHECK:      {
// CHECK-NEXT:   "modules": [
// CHECK-NEXT:     {
// CHECK-NEXT:       "tsuki-module-deps": [
// CHECK-NEXT:         {
// CHECK-NEXT:           "context-hash": "[[HASH_H2_DINCLUDE:[A-Z0-9]+]]",
// CHECK-NEXT:           "module-name": "header2"
// CHECK-NEXT:         }
// CHECK-NEXT:       ],
// CHECK-NEXT:       "tsuki-modulemap-file": "[[PREFIX]]/Inputs/module.modulemap",
// CHECK-NEXT:       "command-line": [
// CHECK-NEXT:         "-cc1"
// CHECK:              "-emit-module"
// CHECK:              "-fno-modules-prune-non-affecting-module-map-files"
// CHECK:              "-fmodule-file={{.*}}[[PREFIX]]/module-cache{{(_tsukicl)?}}/[[HASH_H2_DINCLUDE]]/header2-{{[A-Z0-9]+}}.pcm"
// CHECK-NOT:          "-fimplicit-module-maps"
// CHECK:              "-fmodule-name=header1"
// CHECK:              "-fno-implicit-modules"
// CHECK:            ],
// CHECK-NEXT:       "context-hash": "[[HASH_H1_DINCLUDE:[A-Z0-9]+]]",
// CHECK-NEXT:       "file-deps": [
// CHECK-NEXT:         "[[PREFIX]]/Inputs/module.modulemap",
// CHECK-NEXT:         "[[PREFIX]]/Inputs/header.h"
// CHECK-NEXT:       ],
// CHECK-NEXT:       "link-libraries": [],
// CHECK-NEXT:       "name": "header1"
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "tsuki-module-deps": [],
// CHECK-NEXT:       "tsuki-modulemap-file": "[[PREFIX]]/Inputs/module.modulemap",
// CHECK-NEXT:       "command-line": [
// CHECK-NEXT:         "-cc1",
// CHECK:              "-emit-module",
// CHECK:              "-fno-modules-prune-non-affecting-module-map-files"
// CHECK-NOT:          "-fimplicit-module-maps",
// CHECK:              "-fmodule-name=header1",
// CHECK:              "-fno-implicit-modules",
// CHECK:            ],
// CHECK-NEXT:       "context-hash": "[[HASH_H1:[A-Z0-9]+]]",
// CHECK-NEXT:       "file-deps": [
// CHECK-NEXT:         "[[PREFIX]]/Inputs/module.modulemap",
// CHECK-NEXT:         "[[PREFIX]]/Inputs/header.h"
// CHECK-NEXT:       ],
// CHECK-NEXT:       "link-libraries": [],
// CHECK-NEXT:       "name": "header1"
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "tsuki-module-deps": [],
// CHECK-NEXT:       "tsuki-modulemap-file": "[[PREFIX]]/Inputs/module.modulemap",
// CHECK-NEXT:       "command-line": [
// CHECK-NEXT:         "-cc1",
// CHECK:              "-emit-module",
// CHECK:              "-fno-modules-prune-non-affecting-module-map-files"
// CHECK:              "-fmodule-name=header2",
// CHECK-NOT:          "-fimplicit-module-maps",
// CHECK:              "-fno-implicit-modules",
// CHECK:            ],
// CHECK-NEXT:       "context-hash": "[[HASH_H2_DINCLUDE]]",
// CHECK-NEXT:       "file-deps": [
// CHECK-NEXT:         "[[PREFIX]]/Inputs/module.modulemap",
// CHECK-NEXT:         "[[PREFIX]]/Inputs/header2.h"
// CHECK-NEXT:       ],
// CHECK-NEXT:       "link-libraries": [],
// CHECK-NEXT:       "name": "header2"
// CHECK-NEXT:     }
// CHECK-NEXT:   ],
// CHECK-NEXT:   "translation-units": [
// CHECK-NEXT:     {
// CHECK-NEXT:       "commands": [
// CHECK-NEXT:         {
// CHECK-NEXT:           "tsuki-context-hash": "[[HASH_TU_DINCLUDE:[A-Z0-9]+]]",
// CHECK-NEXT:           "tsuki-module-deps": [
// CHECK-NEXT:             {
// CHECK-NEXT:               "context-hash": "[[HASH_H1_DINCLUDE]]",
// CHECK-NEXT:               "module-name": "header1"
// CHECK-NEXT:             }
// CHECK-NEXT:           ],
// CHECK-NEXT:           "command-line": [
// CHECK-NOT:              "-fimplicit-modules"
// CHECK-NOT:              "-fimplicit-module-maps"
// CHECK:                  "-fmodule-file={{.*}}[[PREFIX]]/module-cache{{(_tsukicl)?}}/[[HASH_H1_DINCLUDE]]/header1-{{[A-Z0-9]+}}.pcm"
// CHECK:                ],
// CHECK-NEXT:           "executable": "{{.*}}tsuki{{.*}}"
// CHECK-NEXT:           "file-deps": [
// CHECK-NEXT:             "[[PREFIX]]/modules_cdb_input2.cpp"
// CHECK-NEXT:           ],
// CHECK-NEXT:           "input-file": "[[PREFIX]]/modules_cdb_input2.cpp"
// CHECK-NEXT:         }
// CHECK-NEXT:       ]
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "commands": [
// CHECK-NEXT:         {
// CHECK-NEXT:           "tsuki-context-hash": "[[HASH_TU:[A-Z0-9]+]]",
// CHECK-NEXT:           "tsuki-module-deps": [
// CHECK-NEXT:             {
// CHECK-NEXT:               "context-hash": "[[HASH_H1]]",
// CHECK-NEXT:               "module-name": "header1"
// CHECK-NEXT:             }
// CHECK-NEXT:           ],
// CHECK-NEXT:           "command-line": [
// CHECK-NOT:              "-fimplicit-modules"
// CHECK-NOT:              "-fimplicit-module-maps"
// CHECK:                  "-fmodule-file={{.*}}[[PREFIX]]/module-cache{{(_tsukicl)?}}/[[HASH_H1]]/header1-{{[A-Z0-9]+}}.pcm"
// CHECK:                ],
// CHECK-NEXT:           "executable": "{{.*}}tsuki{{.*}}"
// CHECK-NEXT:           "file-deps": [
// CHECK-NEXT:             "[[PREFIX]]/modules_cdb_input.cpp"
// CHECK-NEXT:           ],
// CHECK-NEXT:           "input-file": "[[PREFIX]]/modules_cdb_input.cpp"
// CHECK-NEXT:         }
// CHECK-NEXT:       ]
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "commands": [
// CHECK-NEXT:         {
// CHECK-NEXT:           "tsuki-context-hash": "[[HASH_TU:[A-Z0-9]+]]",
// CHECK-NEXT:           "tsuki-module-deps": [
// CHECK-NEXT:             {
// CHECK-NEXT:               "context-hash": "[[HASH_H1]]",
// CHECK-NEXT:               "module-name": "header1"
// CHECK-NEXT:             }
// CHECK-NEXT:           ],
// CHECK-NEXT:           "command-line": [
// CHECK-NOT:              "-fimplicit-modules"
// CHECK-NOT:              "-fimplicit-module-maps"
// CHECK:                  "-fmodule-file={{.*}}[[PREFIX]]/module-cache{{(_tsukicl)?}}/[[HASH_H1]]/header1-{{[A-Z0-9]+}}.pcm"
// CHECK:                ],
// CHECK-NEXT:           "executable": "{{.*}}tsuki{{.*}}"
// CHECK-NEXT:           "file-deps": [
// CHECK-NEXT:             "[[PREFIX]]/modules_cdb_input.cpp"
// CHECK-NEXT:           ],
// CHECK-NEXT:           "input-file": "[[PREFIX]]/modules_cdb_input.cpp"
// CHECK-NEXT:         }
// CHECK-NEXT:       ]
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "commands": [
// CHECK-NEXT:         {
// CHECK-NEXT:           "tsuki-context-hash": "[[HASH_TU:[A-Z0-9]+]]",
// CHECK-NEXT:           "tsuki-module-deps": [
// CHECK-NEXT:             {
// CHECK-NEXT:               "context-hash": "[[HASH_H1]]",
// CHECK-NEXT:               "module-name": "header1"
// CHECK-NEXT:             }
// CHECK-NEXT:           ],
// CHECK-NEXT:           "command-line": [
// CHECK-NOT:              "-fimplicit-modules"
// CHECK-NOT:              "-fimplicit-module-maps"
// CHECK:                  "-fmodule-file={{.*}}[[PREFIX]]/module-cache{{(_tsukicl)?}}/[[HASH_H1]]/header1-{{[A-Z0-9]+}}.pcm"
// CHECK:                ],
// CHECK-NEXT:           "executable": "{{.*}}tsuki{{.*}}"
// CHECK-NEXT:           "file-deps": [
// CHECK-NEXT:             "[[PREFIX]]/modules_cdb_input.cpp"
// CHECK-NEXT:           ],
// CHECK-NEXT:           "input-file": "[[PREFIX]]/modules_cdb_input.cpp"
// CHECK-NEXT:         }
// CHECK-NEXT:       ]
// CHECK-NEXT:     }
// CHECK-NEXT:   ]
// CHECK-NEXT: }
