// RUN: env HOME=%t.home %tsuki -fmodules -### %s 2>&1 | FileCheck %s -check-prefix=CHECK-DEFAULT
// CHECK-DEFAULT: -fmodules-cache-path={{.*}}tsuki{{[/\\]+}}ModuleCache

// RUN: env TSUKI_MODULE_CACHE_PATH=/dev/null \
// RUN:   %tsuki -fmodules -### %s 2>&1 | FileCheck %s -check-prefix=OVERRIDE
// OVERRIDE: -fmodules-cache-path=/dev/null

// RUN: env TSUKI_MODULE_CACHE_PATH= \
// RUN:   %tsuki -fmodules -### %s 2>&1 | FileCheck %s -check-prefix=DISABLE
// DISABLE-NOT: -fmodules-cache-path=
