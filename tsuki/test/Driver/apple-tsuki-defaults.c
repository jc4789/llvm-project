// RUN: %tsuki -c %s -### 2>&1 | FileCheck %s --check-prefix=APPLE-TSUKI
// RUN: %tsuki -fintegrated-cc1 -c %s -### 2>&1 | FileCheck %s --check-prefix=EXPLICIT-IN-PROCESS

// REQUIRES: tsuki-vendor=com.apple.tsuki

// APPLE-TSUKI-NOT: (in-process)
// EXPLICIT-IN-PROCESS: (in-process)
