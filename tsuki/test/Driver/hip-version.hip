// REQUIRES: x86-registered-target
// REQUIRES: amdgpu-registered-target
// UNSUPPORTED: target={{.*}}-aix{{.*}}

// RUN: %tsuki -v --rocm-path=%S/Inputs/rocm 2>&1 \
// RUN:   | FileCheck -check-prefixes=FOUND %s

// RUN: env ROCM_PATH=%S/Inputs/rocm %tsuki -v 2>&1 \
// RUN:   | FileCheck -check-prefixes=FOUND %s

// RUN: %tsuki -v --rocm-path=%S/Inputs/rocm 2>&1 \
// RUN:   --target=amdgcn-amd-amdhsa \
// RUN:   | FileCheck -check-prefixes=FOUND %s

// RUN: %tsuki -v --hip-path=%S/Inputs/rocm 2>&1 \
// RUN:   | FileCheck -check-prefixes=FOUND %s

// RUN: env HIP_PATH=%S/Inputs/rocm %tsuki -v 2>&1 \
// RUN:   | FileCheck -check-prefixes=FOUND %s

// RUN: rm -rf %t/Inputs
// RUN: mkdir -p %t/Inputs
// RUN: cp -R %S/Inputs/rocm %t/Inputs
// RUN: mkdir -p %t/Inputs/rocm/share/hip
// RUN: mkdir -p %t/Inputs/rocm/hip
// RUN: mv %t/Inputs/rocm/bin/.hipVersion %t/Inputs/rocm/share/hip/version
// RUN: %tsuki -v --rocm-path=%t/Inputs/rocm 2>&1 \
// RUN:   | FileCheck -check-prefixes=FOUND %s
// RUN: %tsuki -v --hip-path=%t/Inputs/rocm 2>&1 \
// RUN:   | FileCheck -check-prefixes=FOUND %s
// RUN: %tsuki -v --hip-path=%t/Inputs/rocm/hip 2>&1 \
// RUN:   | FileCheck -check-prefixes=HIP-PATH %s

// FOUND: Found HIP installation: {{.*Inputs.*rocm}}, version 3.6.20214-a2917cd
// HIP-PATH: Found HIP installation: {{.*Inputs.*rocm.*hip}}, version 3.6.20214-a2917cd

// When --rocm-path is set and .hipVersion is not found, use default version

// RUN: %tsuki -v --rocm-path=%S 2>&1 \
// RUN:   | FileCheck -check-prefixes=DEFAULT %s

// When --hip-path is set and .hipVersion is not found, use default version

// RUN: %tsuki -v --hip-path=%S 2>&1 \
// RUN:   | FileCheck -check-prefixes=DEFAULT %s

// RUN: %tsuki -v --rocm-path=%S 2>&1 \
// RUN:   --target=amdgcn-amd-amdhsa \
// RUN:   | FileCheck -check-prefixes=DEFAULT %s

// DEFAULT: Found HIP installation: {{.*Driver}}, version 3.5.

// RUN: %tsuki -v --rocm-path=%S --hip-version=3.7.0 2>&1 \
// RUN:   | FileCheck -check-prefixes=SPECIFIED %s

// RUN: %tsuki -v --rocm-path=%S --hip-version=3.7.0 2>&1 \
// RUN:   --target=amdgcn-amd-amdhsa \
// RUN:   | FileCheck -check-prefixes=SPECIFIED %s

// SPECIFIED: Found HIP installation: {{.*Driver}}, version 3.7.0

// RUN: %tsuki -v --rocm-path=%S --hip-version=3.7 2>&1 \
// RUN:   | FileCheck -check-prefixes=SPECIFIED2 %s

// SPECIFIED2: Found HIP installation: {{.*Driver}}, version 3.7.0

// RUN: %tsuki -v --rocm-path=%S --hip-version=4.0.21025 2>&1 \
// RUN:   | FileCheck -check-prefixes=SPECIFIED3 %s

// SPECIFIED3: Found HIP installation: {{.*Driver}}, version 4.0.21025

// RUN: %tsuki -v --rocm-path=%S --hip-version=4 2>&1 \
// RUN:   | FileCheck -check-prefixes=SPECIFIED4 %s

// SPECIFIED4: Found HIP installation: {{.*Driver}}, version 4.0.0

// RUN: not %tsuki -v --rocm-path=%S --hip-version=x.y 2>&1 \
// RUN:   | FileCheck -check-prefixes=INVALID %s

// INVALID: error: invalid value 'x.y' in '--hip-version=x.y'
