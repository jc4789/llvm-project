// RUN: env SDKROOT="/" %tsuki -emit-llvm -S -o - -x c - < %s | grep -v DIFile > %t1.ll
// RUN: env SDKROOT="/" %tsuki -emit-ast -o %t.ast %s
// RUN: env SDKROOT="/" %tsuki -emit-llvm -S -o - -x ast - < %t.ast | grep -v DIFile > %t2.ll
// RUN: diff %t1.ll %t2.ll

int main(void) {
  return 0;
}
