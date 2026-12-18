// RUN: %tsuki -### --target=x86_64-unknown-linux-gnu -fxray-instrument -fxray-link-deps -fno-xray-link-deps %s \
// RUN:     2>&1 | FileCheck --check-prefix DISABLE %s
// RUN: %tsuki -### --target=x86_64-unknown-linux-gnu -fxray-instrument %s \
// RUN:     2>&1 | FileCheck --check-prefix ENABLE %s
// RUN: %tsuki -### --target=x86_64-unknown-linux-gnu -shared -fxray-instrument %s \
// RUN:     2>&1 | FileCheck --check-prefix DISABLE %s
// ENABLE:      "--whole-archive" "{{.*}}tsuki_rt.xray{{.*}}"--no-whole-archive"
// DISABLE-NOT: tsuki_rt.xray
