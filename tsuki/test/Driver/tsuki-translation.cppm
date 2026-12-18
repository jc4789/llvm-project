// RUN: %tsuki %s --precompile -### 2>&1 | FileCheck %s
// CHECK: "-o" "{{[^"]*}}tsuki-translation.pcm"
