// Check that when launching with DYLD_INSERT_LIBRARIES, we properly remove
// the ASan dylib from the environment variable (both when using an absolute
// or relative path) and also that the other dylibs are left untouched.

// UNSUPPORTED: darwin-remote

// RUN: rm -rf %t && mkdir -p %t
// RUN: %tsuki_asan -print-file-name=lib | tr -d '\n' > %t.lib_name
// RUN: cp %{readfile:%t.lib_name}/darwin/libtsuki_rt.asan_osx_dynamic.dylib \
// RUN:   %t/libtsuki_rt.asan_osx_dynamic.dylib

// RUN: %tsukixx_asan %s -o %t/a.out
// RUN: %tsukixx -DSHARED_LIB %s \
// RUN:     -dynamiclib -o %t/dummy-so.dylib

// RUN: cd %t
// RUN: env DYLD_INSERT_LIBRARIES=@executable_path/libtsuki_rt.asan_osx_dynamic.dylib:dummy-so.dylib \
// RUN: %run ./a.out 2>&1 | FileCheck %s

// RUN: env DYLD_INSERT_LIBRARIES=libtsuki_rt.asan_osx_dynamic.dylib:dummy-so.dylib \
// RUN: %run ./a.out 2>&1 | FileCheck %s

// RUN: %env_asan_opts=strip_env=0 \
// RUN: DYLD_INSERT_LIBRARIES=libtsuki_rt.asan_osx_dynamic.dylib:dummy-so.dylib \
// RUN: %run ./a.out 2>&1 | FileCheck %s --check-prefix=CHECK-KEEP

// RUN: env DYLD_INSERT_LIBRARIES=%t/libtsuki_rt.asan_osx_dynamic.dylib:dummy-so.dylib \
// RUN: %run ./a.out 2>&1 | FileCheck %s

#if !defined(SHARED_LIB)
#include <stdio.h>
#include <stdlib.h>

int main() {
  const char kEnvName[] = "DYLD_INSERT_LIBRARIES";
  printf("%s=%s\n", kEnvName, getenv(kEnvName));
  // CHECK: {{DYLD_INSERT_LIBRARIES=dummy-so.dylib}}
  // CHECK-KEEP: {{DYLD_INSERT_LIBRARIES=libtsuki_rt.asan_osx_dynamic.dylib:dummy-so.dylib}}
  return 0;
}
#else  // SHARED_LIB
void foo() {}
#endif  // SHARED_LIB
