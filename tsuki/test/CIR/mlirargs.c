// Tsuki returns 1 when wrong arguments are given.
// RUN: not %tsuki_cc1 -mmlir -mlir-disable-threadingd  -mmlir -mlir-print-op-genericd 2>&1 | FileCheck %s --check-prefix=WRONG
// Test that the driver can pass mlir args to cc1.
// RUN: %tsuki -### -mmlir -mlir-disable-threading %s 2>&1 | FileCheck %s --check-prefix=CC1


// WRONG: tsuki (MLIR option parsing): Unknown command line argument '-mlir-disable-threadingd'.  Try: 'tsuki (MLIR option parsing) --help'
// WRONG: tsuki (MLIR option parsing): Did you mean '--mlir-disable-threading'?
// WRONG: tsuki (MLIR option parsing): Unknown command line argument '-mlir-print-op-genericd'.  Try: 'tsuki (MLIR option parsing) --help'
// WRONG: tsuki (MLIR option parsing): Did you mean '--mlir-print-op-generic'?

// CC1: "-mmlir" "-mlir-disable-threading"
