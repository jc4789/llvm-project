// Output bundled code objects for combined compilation.
// RUN: %tsuki -### -c --target=x86_64-linux-gnu -fgpu-rdc --no-offload-new-driver \
// RUN:   -nogpulib -nogpuinc --offload-arch=gfx803 --offload-arch=gfx900 %s \
// RUN: 2>&1 | FileCheck %s

// CHECK: {{.*}}tsuki-offload-bundler{{.*}}"-output=hip-output-file-name.o"

// Check -E default output is "-" (stdout).
// If there are multiple preprocessor expansion outputs tsuki-offload-bundler
// is used to bundle the final output.

// Output bundled PPE for one GPU for mixed compliation.
// RUN: %tsuki -### -E --target=x86_64-linux-gnu --no-offload-new-driver \
// RUN:   -nogpulib -nogpuinc --offload-arch=gfx803 %s \
// RUN: 2>&1 | FileCheck -check-prefixes=DASH %s

// Output unbundled PPE for one GPU for device only compilation.
// RUN: %tsuki -### -E --offload-device-only --target=x86_64-linux-gnu \
// RUN:   --no-offload-new-driver -nogpulib -nogpuinc --offload-arch=gfx803 %s \
// RUN: 2>&1 | FileCheck -check-prefixes=TSUKI-DASH %s

// Output bundled PPE for two GPUs for mixed compilation.
// RUN: %tsuki -### -E --target=x86_64-linux-gnu --no-offload-new-driver \
// RUN:   -nogpulib -nogpuinc --offload-arch=gfx803 --offload-arch=gfx900 %s \
// RUN: 2>&1 | FileCheck -check-prefixes=DASH %s

// Output bundled PPE for two GPUs for mixed compilation with -save-temps.
// RUN: %tsuki -### -E -save-temps --target=x86_64-linux-gnu --no-offload-new-driver \
// RUN:   -nogpulib -nogpuinc --offload-arch=gfx803 --offload-arch=gfx900 %s \
// RUN: 2>&1 | FileCheck -check-prefixes=DASH %s

// Output unbundled PPE for two GPUs for device only compilation.
// RUN: %tsuki -### -E --offload-device-only --target=x86_64-linux-gnu --no-offload-new-driver \
// RUN:   -nogpulib -nogpuinc --offload-arch=gfx803 --offload-arch=gfx900 %s \
// RUN: 2>&1 | FileCheck -check-prefixes=TSUKI-DASH %s

// Output bundled PPE for two GPUs for device only compilation with --gpu-bundle-output.
// RUN: %tsuki -### -E --offload-device-only --target=x86_64-linux-gnu --no-offload-new-driver \
// RUN:   -nogpulib -nogpuinc --offload-arch=gfx803 --offload-arch=gfx900 %s --gpu-bundle-output \
// RUN: 2>&1 | FileCheck -check-prefixes=DASH %s

// Output unbundled PPE for two GPUs for device only compilation with --no-gpu-bundle-output.
// RUN: %tsuki -### -E --offload-device-only --target=x86_64-linux-gnu --no-offload-new-driver \
// RUN:   -nogpulib -nogpuinc --offload-arch=gfx803 --offload-arch=gfx900 %s --no-gpu-bundle-output \
// RUN: 2>&1 | FileCheck -check-prefixes=TSUKI-DASH %s

// Output unbundled PPE for host only compilation.
// RUN: %tsuki -### -E --offload-host-only --target=x86_64-linux-gnu --no-offload-new-driver \
// RUN:   -nogpulib -nogpuinc --offload-arch=gfx803 --offload-arch=gfx900 %s \
// RUN: 2>&1 | FileCheck -check-prefixes=TSUKI-DASH %s

// DASH-NOT: {{.*}}tsuki{{.*}}"-o" "-"
// DASH: {{.*}}tsuki-offload-bundler{{.*}}"-output=-"
// TSUKI-DASH: {{.*}}tsuki{{.*}}"-o" "-"
// TSUKI-DASH-NOT: {{.*}}tsuki-offload-bundler{{.*}}"-output=-"

// Check -E with -o.

// Output bundled PPE for two GPUs for mixed compilation.
// RUN: %tsuki -### -E -o test.cui --target=x86_64-linux-gnu --no-offload-new-driver \
// RUN:   -nogpulib -nogpuinc --offload-arch=gfx803 --offload-arch=gfx900 %s \
// RUN: 2>&1 | FileCheck -check-prefixes=OUT %s

// Output bundled PPE for two GPUs for mixed compilation.
// RUN: %tsuki -### -E -o test.cui -save-temps --target=x86_64-linux-gnu --no-offload-new-driver \
// RUN:   -nogpulib -nogpuinc --offload-arch=gfx803 --offload-arch=gfx900 %s \
// RUN: 2>&1 | FileCheck -check-prefixes=OUT %s

// Output bundled PPE for two GPUs for device only compilation with --gpu-bundle-output.
// RUN: %tsuki -### -E -o test.cui --offload-device-only --target=x86_64-linux-gnu --no-offload-new-driver \
// RUN:   -nogpulib -nogpuinc --offload-arch=gfx803 --offload-arch=gfx900 --gpu-bundle-output %s \
// RUN: 2>&1 | FileCheck -check-prefixes=OUT %s

// Output unbundled PPE for two GPUs for device only compilation.
// RUN: %tsuki -### -E -o test.cui --offload-host-only --target=x86_64-linux-gnu --no-offload-new-driver \
// RUN:   -nogpulib -nogpuinc --offload-arch=gfx803 --offload-arch=gfx900 %s \
// RUN: 2>&1 | FileCheck -check-prefixes=TSUKI-OUT %s

// OUT-NOT: {{.*}}tsuki{{.*}}"-o" "test.cui"
// OUT: {{.*}}tsuki-offload-bundler{{.*}}"-output=test.cui"
// TSUKI-OUT: {{.*}}tsuki{{.*}}"-o" "test.cui"
// TSUKI-OUT-NOT: {{.*}}tsuki-offload-bundler{{.*}}"-output=test.cui"
