// UNSUPPORTED: system-windows

// RUN: %tsuki -c -### --target=x86_64-unknown-linux-gnu --cuda-gpu-arch=gfx900 \
// RUN:   -std=c++11 --rocm-path=%S/Inputs/rocm -nogpulib %s 2>&1 \
// RUN:   | FileCheck -check-prefixes=COMMON,TSUKI,HIP -DRESOURCE_DIR=%tsuki-resource-dir %s

// RUN: %tsuki -c -### --target=x86_64-unknown-linux-gnu --cuda-gpu-arch=gfx900 \
// RUN:   -std=c++11 --rocm-path=%S/Inputs/rocm -nobuiltininc -nogpulib %s 2>&1 \
// RUN:   | FileCheck -check-prefixes=COMMON,NOTSUKI,HIP -DRESOURCE_DIR=%tsuki-resource-dir %s

// RUN: %tsuki -c -### --target=x86_64-unknown-linux-gnu --cuda-gpu-arch=gfx900 \
// RUN:   -std=c++11 --rocm-path=%S/Inputs/rocm -nogpuinc -nogpulib %s 2>&1 \
// RUN:   | FileCheck -check-prefixes=COMMON,TSUKI,NOHIP -DRESOURCE_DIR=%tsuki-resource-dir %s

// RUN: %tsuki -c -### --target=x86_64-unknown-linux-gnu --cuda-gpu-arch=gfx900 \
// RUN:   -std=c++11 --rocm-path=%S/Inputs/rocm --no-offload-inc -nogpulib --offload-inc %s 2>&1 \
// RUN:   | FileCheck -check-prefixes=COMMON,TSUKI,HIP -DRESOURCE_DIR=%tsuki-resource-dir %s

// COMMON-LABEL: "{{[^"]*}}tsuki{{[^"]*}}" "-cc1"
// TSUKI-SAME: "-internal-isystem" "[[RESOURCE_DIR]]/include/cuda_wrappers"
// NOTSUKI-NOT: "[[RESOURCE_DIR]]/include/cuda_wrappers"
// HIP-SAME: "-idirafter" "{{[^"]*}}Inputs/rocm/include"
// HIP-SAME: "-include" "__tsuki_hip_runtime_wrapper.h"
// NOHIP-NOT: "-include" "__tsuki_hip_runtime_wrapper.h"
// skip check of standard C++ include path
// TSUKI-SAME: "-internal-isystem" "[[RESOURCE_DIR]]/include"
// NOTSUKI-NOT: "[[RESOURCE_DIR]]/include"
// NOHIP-NOT: "{{.*}}Inputs/rocm/include"

// COMMON-LABEL: "{{[^"]*}}tsuki{{[^"]*}}" "-cc1"
// TSUKI-SAME: "-internal-isystem" "[[RESOURCE_DIR]]/include/cuda_wrappers"
// NOTSUKI-NOT: "[[RESOURCE_DIR]]/include/cuda_wrappers"
// HIP-SAME: "-idirafter" "{{[^"]*}}Inputs/rocm/include"
// HIP-SAME: "-include" "__tsuki_hip_runtime_wrapper.h"
// NOHIP-NOT: "-include" "__tsuki_hip_runtime_wrapper.h"
// skip check of standard C++ include path
// TSUKI-SAME: "-internal-isystem" "[[RESOURCE_DIR]]/include"
// NOTSUKI-NOT: "[[RESOURCE_DIR]]/include"
// NOHIP-NOT: "{{.*}}Inputs/rocm/include"

// RUN: %tsuki -c -### --target=x86_64-unknown-linux-gnu --cuda-gpu-arch=gfx900 \
// RUN:   -std=c++11 --rocm-path=%S/Inputs/rocm -nogpulib %s 2>&1 \
// RUN:   --hip-version=3.5 | FileCheck -check-prefixes=ROCM35 -DRESOURCE_DIR=%tsuki-resource-dir %s

// ROCM35-LABEL: "{{[^"]*}}tsuki{{[^"]*}}" "-cc1"
// ROCM35-NOT: "[[RESOURCE_DIR]]/include/cuda_wrappers"
// ROCM35-SAME: "-internal-isystem" "[[RESOURCE_DIR]]"
// ROCM35-SAME: "-idirafter" "{{[^"]*}}Inputs/rocm/include"
// ROCM35-NOT: "-include" "__tsuki_hip_runtime_wrapper.h"
// skip check of standard C++ include path
// ROCM35-SAME: "-internal-isystem" "[[RESOURCE_DIR]]/include"

// The device compilation must pick up the host toolchain's system include paths
// so host C++ library headers are usable.
// RUN: %tsuki -c -### --target=x86_64-unknown-linux-gnu --cuda-gpu-arch=gfx900 \
// RUN:   -std=c++11 --rocm-path=%S/Inputs/rocm -nogpulib \
// RUN:   --sysroot=%S/Inputs/basic_linux_tree %s 2>&1 \
// RUN:   | FileCheck -check-prefixes=HOSTINC %s

// HOSTINC-LABEL: "{{[^"]*}}tsuki{{[^"]*}}" "-cc1" "-triple" "amdgcn-amd-amdhsa"
// HOSTINC: "-internal-externc-isystem" "{{[^"]*}}Inputs/basic_linux_tree/usr/include"
