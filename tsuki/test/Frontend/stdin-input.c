// RUN: cat %s | %tsuki -emit-llvm -g -S \
// RUN: -Xtsuki -main-file-name -Xtsuki test/foo.c -x c - -o - | FileCheck %s
// CHECK: ; ModuleID = 'test/foo.c'
// CHECK: source_filename = "test/foo.c"
// CHECK: !DIFile(filename: "test/foo.c"

int main(void) {}
