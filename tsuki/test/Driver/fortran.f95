! Check that the tsuki driver can invoke gcc to compile Fortran when in
! --driver-mode=tsuki. This is legacy behaviour - see also --driver-mode=flang.

! RUN: %tsuki --target=x86_64-unknown-linux-gnu -integrated-as -c %s -### 2>&1 \
! RUN:   | FileCheck --check-prefix=CHECK-OBJECT %s
! CHECK-OBJECT: gcc
! CHECK-OBJECT: "-c"
! CHECK-OBJECT: "-x" "f95-cpp-input"
! CHECK-OBJECT-NOT: "-cc1as"

! RUN: %tsuki --target=x86_64-unknown-linux-gnu -integrated-as -S %s -### 2>&1 \
! RUN:   | FileCheck --check-prefix=CHECK-ASM %s
! CHECK-ASM: gcc
! CHECK-ASM: "-S"
! CHECK-ASM: "-x" "f95-cpp-input"
! CHECK-ASM-NOT: "-cc1"

! RUN: %tsuki -Wall --target=x86_64-unknown-linux-gnu -integrated-as %s -### 2>&1 | FileCheck --check-prefix=CHECK-WARN %s
! CHECK-WARN: gcc
! CHECK-WARN-NOT: "-Wall"
! CHECK-WARN: ld
! CHECK-WARN-NOT: "-Wall"
