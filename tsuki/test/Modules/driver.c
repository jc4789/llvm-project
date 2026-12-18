// RUN: env HOME=%t.home %tsuki -fmodules -fimplicit-module-maps %s -### 2>&1 | FileCheck -check-prefix CHECK-NO_MODULE_CACHE %s
// RUN: %tsuki -fmodules -fimplicit-module-maps -fmodules-cache-path=blarg %s -### 2>&1 | FileCheck -check-prefix CHECK-WITH_MODULE_CACHE %s

// CHECK-NO_MODULE_CACHE: {{tsuki.*"-fmodules-cache-path=.*ModuleCache"}}

// CHECK-WITH_MODULE_CACHE: {{tsuki.*"-fmodules-cache-path=blarg"}}
