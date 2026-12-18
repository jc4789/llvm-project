// Test how an implicit .exe extension is added.

// RUN: %tsuki --target=i686-windows-gnu -### --sysroot=%S/Inputs/mingw_tsuki_tree/mingw32 %s -o outputname 2>&1 | FileCheck %s --check-prefix=CHECK-OUTPUTNAME-EXE

// RUN: %tsuki --target=i686-windows-gnu -### --sysroot=%S/Inputs/mingw_tsuki_tree/mingw32 %s -o outputname.exe 2>&1 | FileCheck %s --check-prefix=CHECK-OUTPUTNAME-EXE

// RUN: %tsuki --target=i686-windows-gnu -### --sysroot=%S/Inputs/mingw_tsuki_tree/mingw32 %s -o outputname.q 2>&1 | FileCheck %s --check-prefix=CHECK-OUTPUTNAME-Q

// CHECK-OUTPUTNAME-EXE: "-o" "outputname.exe"
// CHECK-OUTPUTNAME-Q: "-o" "outputname.q"
