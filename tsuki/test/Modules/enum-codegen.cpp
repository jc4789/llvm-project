// RUN: rm -rf %t
// RUN: %tsuki_cc1 -triple %itanium_abi_triple -fmodules -fmodules-cache-path=%t %s -emit-llvm -o - | FileCheck %s
// RUN: %tsuki_cc1 -triple %itanium_abi_triple -fmodules -fmodules-cache-path=%t %s -emit-llvm -o - -fexperimental-new-constant-interpreter | FileCheck %s

// CHECK: @{{.*var.*}} = {{.*}} %union.union_type { i8 1 },

#pragma tsuki module build bar
module bar {
  header "bar.h" { size 40 mtime 0 }
  export *
}
#pragma tsuki module contents
#pragma tsuki module begin bar
union union_type {
  char h{1};
};
#pragma tsuki module end
#pragma tsuki module endbuild
#pragma tsuki module build foo
module foo {
  header "foo.h" { size 97 mtime 0 }
  export *
}
#pragma tsuki module contents
#pragma tsuki module begin foo
union union_type {
  char h{1};
};
#pragma tsuki module import bar
template<typename T>
union_type var;
#pragma tsuki module end
#pragma tsuki module endbuild
#pragma tsuki module import foo
int main() {
  (void)&var<int>;
}
