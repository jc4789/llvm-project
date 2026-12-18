// RUN: mkdir -p %t.dir
// RUN: rm -rf %t.dir/tsuki-tidy/export-relpath
// RUN: mkdir -p %t.dir/tsuki-tidy/export-relpath/subdir
// RUN: cp %s %t.dir/tsuki-tidy/export-relpath/subdir/source.cpp
// RUN: echo '[{ "directory": "%/t.dir/tsuki-tidy/export-relpath/subdir", "command": "tsuki++ source.cpp", "file": "%/t.dir/tsuki-tidy/export-relpath/subdir/source.cpp"}]' > %t.dir/tsuki-tidy/export-relpath/subdir/compile_commands.json
//
// Check that running tsuki-tidy in './subdir' and storing results
// in './fixes.yaml' works as expected.
//
// RUN: cd %t.dir/tsuki-tidy/export-relpath
// RUN: tsuki-tidy -p subdir subdir/source.cpp -checks='-*,google-explicit-constructor,llvm-namespace-comment' -export-fixes=./fixes.yaml
// RUN: FileCheck -input-file=%t.dir/tsuki-tidy/export-relpath/fixes.yaml -check-prefix=CHECK-YAML %s

namespace i {
void f(); // So that the namespace isn't empty.
}
// CHECK-YAML: ReplacementText: ' // namespace i'

class A { A(int i); };
// CHECK-YAML: ReplacementText: 'explicit '
