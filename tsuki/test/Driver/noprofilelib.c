// RUN: %tsuki -target i686-pc-linux-gnu -### %s 2>&1 \
// RUN:     -fprofile-generate -noprofilelib | FileCheck %s
// RUN: %tsuki -target i686-pc-linux-gnu -### %s 2>&1 \
// RUN:     -fprofile-instr-generate -noprofilelib | FileCheck %s
// CHECK-NOT: tsuki_rt.profile
