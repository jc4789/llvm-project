// UNSUPPORTED: system-windows

// RUN:  touch %t.o

// Test HIP runtime lib args specified by --rocm-path.
// RUN: %tsuki -### --hip-link --target=x86_64-linux-gnu \
// RUN:   --rocm-path=%S/Inputs/rocm %t.o 2>&1 \
// RUN:   | FileCheck -check-prefixes=ROCM-PATH %s

// Test HIP runtime lib args specified by environment variable ROCM_PATH.
// RUN: env ROCM_PATH=%S/Inputs/rocm %tsuki -### --hip-link \
// RUN:   --target=x86_64-linux-gnu %t.o 2>&1 \
// RUN:   | FileCheck -check-prefixes=ROCM-PATH %s

// RUN: %tsuki -### --hip-link --target=x86_64-linux-gnu \
// RUN:   --rocm-path=%S/Inputs/rocm %t.o --offload-add-rpath 2>&1 \
// RUN:   | FileCheck -check-prefixes=ROCM-RPATH %s

// RUN: %tsuki -### --hip-link --target=x86_64-linux-gnu \
// RUN:   --rocm-path=%S/Inputs/rocm %t.o -frtlib-add-rpath 2>&1 \
// RUN:   | FileCheck -check-prefixes=ROCM-RPATH %s

// Test that a canonical HIP runtime path is passed to the -rpath flag
// RUN: %tsuki -### --hip-link --target=x86_64-linux-gnu \
// RUN:   --rocm-path=%S/Inputs/rocm/./bin/../include/../ %t.o -frtlib-add-rpath 2>&1 \
// RUN:   | FileCheck -check-prefixes=ROCM-RPATH-CANONICAL %s

// Test detecting latest /opt/rocm-{release} directory.
// RUN: rm -rf %t && mkdir -p %t/opt
// RUN: cp -R %S/Inputs/rocm %t/opt/rocm-3.9.0-1234
// RUN: cp -R %S/Inputs/rocm %t/opt/rocm-3.10.0
// RUN: %tsuki -### --hip-link --target=x86_64-linux-gnu \
// RUN:   --sysroot=%t %t.o 2>&1 \
// RUN:   | FileCheck -check-prefixes=ROCM-REL %s

// Test HIP runtime lib is not linked without --hip-link.
// RUN: %tsuki -### --target=x86_64-linux-gnu \
// RUN:   --rocm-path=%S/Inputs/rocm %t.o 2>&1 \
// RUN:   | FileCheck -check-prefixes=NOHIPRT %s

// Test HIP runtime lib is not linked with -nostdlib.
// RUN: %tsuki -### --hip-link -nostdlib --target=x86_64-linux-gnu \
// RUN:   --rocm-path=%S/Inputs/rocm %t.o 2>&1 \
// RUN:   | FileCheck -check-prefixes=NOHIPRT %s

// Test HIP runtime lib is not linked with -no-hip-rt.
// RUN: %tsuki -### --hip-link -no-hip-rt --target=x86_64-linux-gnu \
// RUN:   --rocm-path=%S/Inputs/rocm %t.o 2>&1 \
// RUN:   | FileCheck -check-prefixes=NOHIPRT %s
// RUN: %tsuki -### --hip-link --no-offloadlib --target=x86_64-linux-gnu \
// RUN:   --rocm-path=%S/Inputs/rocm %t.o 2>&1 \
// RUN:   | FileCheck -check-prefixes=NOHIPRT %s

// Test HIP runtime lib is not linked with -r.
// RUN: %tsuki -### --hip-link -r --target=x86_64-linux-gnu \
// RUN:   --rocm-path=%S/Inputs/rocm %t.o 2>&1 \
// RUN:   | FileCheck -check-prefixes=NOHIPRT %s

// Test HIP runtime lib is linked without hip-link if there is HIP input file.
// RUN: %tsuki -### --target=x86_64-linux-gnu -nogpuinc \
// RUN:   --offload-arch=gfx908 --rocm-path=%S/Inputs/rocm %s 2>&1 \
// RUN:   | FileCheck -check-prefixes=ROCM-PATH %s

// ROCM-PATH: "{{.*/Inputs/rocm/lib/libamdhip64.so}}" "-L[[HIPRT:.*/Inputs/rocm/lib]]"
// ROCM-RPATH: "-rpath" "{{.*/Inputs/rocm/lib}}"
// ROCM-RPATH-CANONICAL: "-rpath" "{{.*/rocm/lib}}"
// ROCM-REL: "{{.*/opt/rocm-3.10.0/lib/libamdhip64.so}}"
// NOHIPRT-NOT: "-L{{.*/Inputs/rocm/lib}}"
// NOHIPRT-NOT: "-rpath" "{{.*/Inputs/rocm/lib}}"
// NOHIPRT-NOT: "libamdhip64.so"
