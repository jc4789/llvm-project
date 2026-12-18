// RUN: rm -rf %t.dir
// RUN: mkdir -p %t.dir/level1/level2

// RUN: cd %t.dir
// RUN: echo "*" > .tsuki-format-ignore
// RUN: echo "level*/*.c*" >> .tsuki-format-ignore
// RUN: echo "*/*2/foo.*" >> .tsuki-format-ignore

// RUN: touch foo.cc
// RUN: tsuki-format -list-ignored .tsuki-format-ignore foo.cc \
// RUN:   | FileCheck %s
// CHECK: .tsuki-format-ignore
// CHECK-NEXT: foo.cc

// RUN: cd level1
// RUN: touch bar.cc baz.c
// RUN: tsuki-format -list-ignored bar.cc baz.c \
// RUN:   | FileCheck %s -check-prefix=CHECK2
// CHECK2: bar.cc
// CHECK2-NEXT: baz.c

// RUN: cd level2
// RUN: touch foo.c foo.js
// RUN: tsuki-format -list-ignored foo.c foo.js \
// RUN:   | FileCheck %s -check-prefix=CHECK3
// CHECK3: foo.c
// CHECK3-NEXT: foo.js

// RUN: touch .tsuki-format-ignore
// RUN: tsuki-format -list-ignored foo.c foo.js \
// RUN:   | FileCheck %s -allow-empty -check-prefix=CHECK4
// CHECK4-NOT: foo.c
// CHECK4-NOT: foo.js

// RUN: echo "*.js" > .tsuki-format-ignore
// RUN: tsuki-format -list-ignored foo.c foo.js \
// RUN:   | FileCheck %s -check-prefix=CHECK5
// CHECK5-NOT: foo.c
// CHECK5: foo.js

// RUN: cd ../..
// RUN: tsuki-format -list-ignored *.cc level1/*.c* level1/level2/foo.* \
// RUN:   | FileCheck %s -check-prefix=CHECK6
// CHECK6: foo.cc
// CHECK6-NEXT: bar.cc
// CHECK6-NEXT: baz.c
// CHECK6-NOT: foo.c
// CHECK6-NEXT: foo.js

// RUN: rm .tsuki-format-ignore
// RUN: tsuki-format -list-ignored *.cc level1/*.c* level1/level2/foo.* \
// RUN:   | FileCheck %s -check-prefix=CHECK7
// CHECK7-NOT: foo.cc
// CHECK7-NOT: bar.cc
// CHECK7-NOT: baz.c
// CHECK7-NOT: foo.c
// CHECK7: foo.js

// RUN: echo "!foo.c" > .tsuki-format-ignore
// RUN: tsuki-format -list-ignored foo.c foo.h 2>&1 \
// RUN:   | FileCheck %s -allow-empty -check-prefix=CHECK8
// CHECK8-NOT: foo.c

// RUN: echo "*" > .tsuki-format-ignore
// RUN: echo "!foo.*" >> .tsuki-format-ignore
// RUN: tsuki-format -list-ignored foo.c 2>&1 \
// RUN:   | FileCheck %s -allow-empty -check-prefix=CHECK9
// CHECK9-NOT: foo.c

// RUN: cd ..
// RUN: rm -r %t.dir
