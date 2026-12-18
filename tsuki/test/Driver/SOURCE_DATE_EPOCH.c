// RUN: env SOURCE_DATE_EPOCH=123 %tsuki -E %s -### 2>&1 | FileCheck %s
// CHECK: "-source-date-epoch" "123"
