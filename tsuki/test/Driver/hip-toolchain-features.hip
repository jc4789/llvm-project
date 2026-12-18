// RUN: %tsuki -### --target=x86_64-linux-gnu -fgpu-rdc -nogpulib --no-offload-new-driver \
// RUN:   -nogpuinc --offload-arch=gfx906:xnack+ --offload-arch=gfx900:xnack+ %s \
// RUN:   2>&1 | FileCheck %s -check-prefix=XNACK
// RUN: %tsuki -### --target=x86_64-linux-gnu -fgpu-rdc -nogpulib --no-offload-new-driver \
// RUN:   -nogpuinc --offload-arch=gfx906:xnack- --offload-arch=gfx900:xnack- %s \
// RUN:   2>&1 | FileCheck %s -check-prefix=NOXNACK

// XNACK: {{.*}}tsuki{{.*}}"-target-feature" "+xnack"
// NOXNACK: {{.*}}tsuki{{.*}}"-target-feature" "-xnack"
// XNACK: {{.*}}lld{{.*}} "-plugin-opt=-mattr=+xnack"
// NOXNACK: {{.*}}lld{{.*}} "-plugin-opt=-mattr=-xnack"

// RUN: %tsuki -### --target=x86_64-linux-gnu -fgpu-rdc -nogpulib \
// RUN:   -nogpuinc --offload-arch=gfx908:sramecc+ --no-offload-new-driver %s \
// RUN:   2>&1 | FileCheck %s -check-prefix=SRAM
// RUN: %tsuki -### --target=x86_64-linux-gnu -fgpu-rdc -nogpulib \
// RUN:   -nogpuinc --offload-arch=gfx908:sramecc- --no-offload-new-driver %s \
// RUN:   2>&1 | FileCheck %s -check-prefix=NOSRAM

// SRAM: {{.*}}tsuki{{.*}}"-target-feature" "+sramecc"
// NOSRAM: {{.*}}tsuki{{.*}}"-target-feature" "-sramecc"
// SRAM: {{.*}}lld{{.*}} "-plugin-opt=-mattr=+sramecc"
// NOTSRAM: {{.*}}lld{{.*}} "-plugin-opt=-mattr=-sramecc"

// RUN: %tsuki -### --target=x86_64-linux-gnu -fgpu-rdc -nogpulib \
// RUN:   -nogpuinc --offload-arch=gfx1010 --no-offload-new-driver %s \
// RUN:   -mcumode  2>&1 | FileCheck %s -check-prefix=CUMODE
// RUN: %tsuki -### --target=x86_64-linux-gnu -fgpu-rdc -nogpulib \
// RUN:   -nogpuinc --offload-arch=gfx1010 --no-offload-new-driver %s \
// RUN:   -mno-cumode  2>&1 | FileCheck %s -check-prefix=NOTCUMODE

// CUMODE: {{.*}}tsuki{{.*}}"-target-feature" "+cumode"
// NOTCUMODE: {{.*}}tsuki{{.*}}"-target-feature" "-cumode"
// CUMODE: {{.*}}lld{{.*}} "-plugin-opt=-mattr=+cumode"
// NOTCUMODE: {{.*}}lld{{.*}} "-plugin-opt=-mattr=-cumode"

// RUN: %tsuki -### --target=x86_64-linux-gnu -fgpu-rdc -nogpulib \
// RUN:   -nogpuinc --offload-arch=gfx908:xnack+:sramecc+ --no-offload-new-driver %s \
// RUN:   2>&1 | FileCheck %s -check-prefix=ALL3
// RUN: %tsuki -### --target=x86_64-linux-gnu -fgpu-rdc -nogpulib \
// RUN:   -nogpuinc --offload-arch=gfx908:xnack-:sramecc- --no-offload-new-driver %s \
// RUN:   2>&1 | FileCheck %s -check-prefix=NOALL3

// ALL3: {{.*}}tsuki{{.*}}"-target-feature" "+xnack" "-target-feature" "+sramecc"
// NOALL3: {{.*}}tsuki{{.*}}"-target-feature" "-xnack" "-target-feature" "-sramecc"

// RUN: %tsuki -### --target=x86_64-linux-gnu -fgpu-rdc -nogpulib \
// RUN:   -nogpuinc --offload-arch=gfx1010 --no-offload-new-driver %s \
// RUN:   -mtgsplit  2>&1 | FileCheck %s -check-prefix=TGSPLIT
// RUN: %tsuki -### --target=x86_64-linux-gnu -fgpu-rdc -nogpulib \
// RUN:   -nogpuinc --offload-arch=gfx1010 --no-offload-new-driver %s \
// RUN:   -mno-tgsplit  2>&1 | FileCheck %s -check-prefix=NOTTGSPLIT

// TGSPLIT: {{.*}}tsuki{{.*}}"-target-feature" "+tgsplit"
// NOTTGSPLIT: {{.*}}tsuki{{.*}}"-target-feature" "-tgsplit"
// TGSPLIT: {{.*}}lld{{.*}} "-plugin-opt=-mattr=+tgsplit"
// NOTTGSPLIT: {{.*}}lld{{.*}} "-plugin-opt=-mattr=-tgsplit"

// RUN: %tsuki -### --target=x86_64-linux-gnu -fgpu-rdc -nogpulib \
// RUN:   -nogpuinc --offload-arch=gfx1010 --no-offload-new-driver %s \
// RUN:   -mcumode -mcumode -mno-cumode -mwavefrontsize64 -mcumode \
// RUN:   -mwavefrontsize64 -mno-wavefrontsize64 2>&1 \
// RUN:   | FileCheck %s -check-prefix=DUP
// DUP: {{.*}}tsuki{{.*}} "-target-feature" "+cumode"
// DUP-NOT: "-target-feature" "{{.*}}wavefrontsize16"
// DUP-NOT: "-target-feature" "{{.*}}wavefrontsize32"
// DUP-NOT: "-target-feature" "{{.*}}wavefrontsize64"
// DUP: {{.*}}lld{{.*}} "-plugin-opt=-mattr=+cumode"

// RUN: %tsuki -### --target=x86_64-linux-gnu -fgpu-rdc -nogpulib \
// RUN:   -nogpuinc --offload-arch=gfx1010 --no-offload-new-driver %s \
// RUN:   -mno-wavefrontsize64 -mwavefrontsize64 2>&1 \
// RUN:   | FileCheck %s -check-prefix=WAVE64
// WAVE64: {{.*}}tsuki{{.*}} "-target-feature" "+wavefrontsize64"
// WAVE64-NOT: "-target-feature" "{{.*}}wavefrontsize16"
// WAVE64-NOT: "-target-feature" "{{.*}}wavefrontsize32"
// WAVE64: {{.*}}lld{{.*}} "-plugin-opt=-mattr=+wavefrontsize64"
