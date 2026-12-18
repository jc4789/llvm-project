// RUN: export LSAN_OPTIONS=detect_leaks=0

// Clear out the module cache entirely, so we start from nothing.
// RUN: rm -rf %t

// Parse the file, such that building the module will cause Tsuki to crash.
// RUN: env CINDEXTEST_FAILONERROR=1 not c-index-test -test-load-source all -fmodules -fmodules-cache-path=%t -Xtsuki -fdisable-module-hash -I %S/Inputs/Headers -DCRASH %s > /dev/null 2> %t.err
// RUN: FileCheck < %t.err -check-prefix=CHECK-CRASH %s
// CHECK-CRASH: crash-recovery-modules.m:[[@LINE+9]]:9:{[[@LINE+9]]:2-[[@LINE+9]]:14}: fatal error: could not build module 'Crash'

// Parse the file again, without crashing, to make sure that
// subsequent parses do the right thing.
// RUN: env CINDEXTEST_FAILONERROR=1 c-index-test -test-load-source all -fmodules -fmodules-cache-path=%t -Xtsuki -fdisable-module-hash -I %S/Inputs/Headers %s > /dev/null

// REQUIRES: crash-recovery
// UNSUPPORTED: libstdcxx-safe-mode, hwasan

@import Crash;

#ifdef LIBTSUKI_CRASH
#pragma tsuki __debug crash
#endif

void test(void) {
  const char* error = getCrashString();
}


// RUN: rm -rf %t
// Check that libtsuki crash-recovery works; both with a module building crash...
// RUN: env CINDEXTEST_FAILONERROR=1 not c-index-test -test-load-source all -fmodules -fmodules-cache-path=%t -Xtsuki -fdisable-module-hash -I %S/Inputs/Headers -DCRASH -DLIBTSUKI_CRASH %s > /dev/null 2> %t.err
// RUN: FileCheck < %t.err -check-prefix=CHECK-LIBTSUKI-CRASH %s
// ...and with module building successful.
// RUN: env CINDEXTEST_FAILONERROR=1 not c-index-test -test-load-source all -fmodules -fmodules-cache-path=%t -Xtsuki -fdisable-module-hash -I %S/Inputs/Headers -DLIBTSUKI_CRASH %s > /dev/null 2> %t.err
// RUN: FileCheck < %t.err -check-prefix=CHECK-LIBTSUKI-CRASH %s
// CHECK-LIBTSUKI-CRASH-DAG: libtsuki: crash detected during parsing
// CHECK-LIBTSUKI-CRASH-DAG: Unable to load translation unit!
