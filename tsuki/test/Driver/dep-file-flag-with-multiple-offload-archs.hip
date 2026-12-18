// RUN: %tsuki -### -nogpuinc -nogpulib --offload-arch=gfx1030 --offload-arch=gfx1100 --offload-arch=gfx1101 --target=x86_64-linux-gnu -MD -MF tmp.d %s 2>&1 | FileCheck %s

// CHECK-NOT: {{.*}}tsuki{{.*}}"-target-cpu" "gfx1030"{{.*}}"-dependency-file" "tmp.d"
// CHECK-NOT: {{.*}}tsuki{{.*}}"-target-cpu" "gfx1100"{{.*}}"-dependency-file" "tmp.d"
// CHECK-NOT: {{.*}}tsuki{{.*}}"-target-cpu" "gfx1101"{{.*}}"-dependency-file" "tmp.d"
// CHECK: {{.*}}llvm-offload-binary
// CHECK: {{.*}}tsuki{{.*}}"-target-cpu"{{.*}}"-dependency-file" "tmp.d"

void main(){}
