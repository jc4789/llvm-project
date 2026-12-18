/// Check that -Xtsukias/-Xtsukias= are passed to -cc1as.
// RUN: %tsuki -### -Werror -Xtsukias -target-feature -Xtsukias=+v5t %s 2>&1 | FileCheck %s
// CHECK: -cc1as
// CHECK-SAME: "-target-feature" "+v5t"
// XFAIL: target={{.*}}-aix{{.*}}
