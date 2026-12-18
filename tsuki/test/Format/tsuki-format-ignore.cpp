// RUN: rm -rf %t.dir
// RUN: mkdir -p %t.dir/level1/level2

// RUN: cd %t.dir
// RUN: echo "*" > .tsuki-format-ignore
// RUN: echo "level*/*.c*" >> .tsuki-format-ignore
// RUN: echo "*/*2/foo.*" >> .tsuki-format-ignore
// RUN: touch foo.cc
// RUN: tsuki-format -verbose .tsuki-format-ignore foo.cc 2>&1 \
// RUN:   | FileCheck %s -allow-empty

// RUN: cd level1
// RUN: touch bar.cc baz.c
// RUN: tsuki-format -verbose bar.cc baz.c 2>&1 | FileCheck %s -allow-empty

// RUN: cd level2
// RUN: touch foo.c foo.js
// RUN: tsuki-format -verbose foo.c foo.js 2>&1 | FileCheck %s -allow-empty

// CHECK-NOT: Formatting

// RUN: touch .tsuki-format-ignore
// RUN: tsuki-format -verbose foo.c foo.js 2>&1 \
// RUN:   | FileCheck %s -check-prefix=CHECK2 -match-full-lines
// CHECK2: Formatting [1/2] foo.c
// CHECK2-NEXT: Formatting [2/2] foo.js

// RUN: echo "*.js" > .tsuki-format-ignore
// RUN: tsuki-format -verbose foo.c foo.js 2>&1 \
// RUN:   | FileCheck %s -check-prefix=CHECK3 -match-full-lines
// CHECK3: Formatting [1/2] foo.c
// CHECK3-NOT: foo.js

// RUN: cd ../..
// RUN: tsuki-format -verbose *.cc level1/*.c* level1/level2/foo.* 2>&1 \
// RUN:   | FileCheck %s -check-prefix=CHECK4 -match-full-lines
// CHECK4: {{Formatting \[1/5] .*foo\.c}}
// CHECK4-NOT: foo.js

// RUN: rm .tsuki-format-ignore
// RUN: tsuki-format -verbose *.cc level1/*.c* level1/level2/foo.* 2>&1 \
// RUN:   | FileCheck %s -check-prefix=CHECK5 -match-full-lines
// CHECK5: {{Formatting \[1/5] .*foo\.cc}}
// CHECK5-NEXT: {{Formatting \[2/5] .*bar\.cc}}
// CHECK5-NEXT: {{Formatting \[3/5] .*baz\.c}}
// CHECK5-NEXT: {{Formatting \[4/5] .*foo\.c}}
// CHECK5-NOT: foo.js

// Check that ignored files are unformatted, but still output.
// RUN: echo "foo.*" > .tsuki-format-ignore
// RUN: echo "int i ;" > foo.c
// RUN: tsuki-format -assume-filename=foo.c < foo.c | diff foo.c -
// RUN: tsuki-format -assume-filename=bar.c < foo.c \
// RUN:   | FileCheck %s -check-prefix=CHECK6 -match-full-lines
// CHECK6: int i;

// RUN: echo "foo.h" > .tsuki-format-ignore
// RUN: echo "!foo.c" >> .tsuki-format-ignore
// RUN: echo "int i ;" > foo.c
// RUN: echo "int i ;" > foo.h
// RUN: tsuki-format -verbose foo.c 2>&1 \
// RUN:   | FileCheck %s -check-prefix=CHECK7 -match-full-lines
// CHECK7: Formatting [1/1] foo.c
// RUN: tsuki-format -verbose foo.h 2>&1 \
// RUN:   | FileCheck %s -check-prefix=CHECK8 -allow-empty
// CHECK8-NOT: int

// RUN: mkdir -p %t.dir/ignore.dir/format.dir
// RUN: echo "ignore.dir/*" > .tsuki-format-ignore
// RUN: echo "!ignore.dir/format.dir/*" >> .tsuki-format-ignore
// RUN: echo "int i ;" > ignore.dir/foo.c
// RUN: echo "int i ;" > ignore.dir/format.dir/bar.c
// RUN: tsuki-format -verbose ignore.dir/**/*.c 2>&1 \
// RUN:   | FileCheck %s -check-prefix=CHECK9 -match-full-lines
// CHECK9: {{Formatting \[1/1] .*ignore\.dir[/\\]format\.dir[/\\]bar\.c}}

// RUN: echo "foo.*" > .tsuki-format-ignore
// RUN: tsuki-format -verbose foo.c 2>&1 \
// RUN:   | FileCheck %s -check-prefix=CHECK10 -allow-empty
// CHECK10-NOT: int
// RUN: echo "!foo.c" >> .tsuki-format-ignore
// RUN: tsuki-format -verbose foo.c 2>&1 \
// RUN:   | FileCheck %s -check-prefix=CHECK11 -match-full-lines
// CHECK11: Formatting [1/1] foo.c

// RUN: echo "!foo.*" > .tsuki-format-ignore
// RUN: tsuki-format -verbose foo.c 2>&1 \
// RUN:   | FileCheck %s -check-prefix=CHECK12 -match-full-lines
// CHECK12: Formatting [1/1] foo.c
// RUN: echo "foo.c" >> .tsuki-format-ignore
// RUN: tsuki-format -verbose foo.c 2>&1 \
// RUN:   | FileCheck %s -check-prefix=CHECK13 -allow-empty
// CHECK13-NOT: int

// RUN: cd ..
// RUN: rm -r %t.dir
