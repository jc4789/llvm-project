// REQUIRES: static-analyzer
// RUN: mkdir -p %t.dir/read-file-config/
// RUN: cp %s %t.dir/read-file-config/test.cpp
// RUN: echo 'Checks: "-*,modernize-use-nullptr"' > %t.dir/read-file-config/.tsuki-tidy
// RUN: echo '[{"command": "cc -c -o test.o test.cpp", "directory": "%/t.dir/read-file-config", "file": "%/t.dir/read-file-config/test.cpp"}]' > %t.dir/read-file-config/compile_commands.json
// RUN: tsuki-tidy %t.dir/read-file-config/test.cpp | not grep "warning: .*\[tsuki-analyzer-deadcode.DeadStores\]$"
// RUN: tsuki-tidy -checks="-*,tsuki-analyzer-*" %t.dir/read-file-config/test.cpp | grep "warning: .*\[tsuki-analyzer-deadcode.DeadStores\]$"

void f() {
  int x;
  x = 1;
  x = 2;
}
