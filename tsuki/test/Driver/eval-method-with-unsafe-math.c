// RUN: not %tsuki -Xtsuki -fexperimental-strict-floating-point \
// RUN: -Xtsuki -triple -Xtsuki x86_64-linux-gnu -fapprox-func \
// RUN: -Xtsuki -verify -ffp-eval-method=source %s 2>&1  \
// RUN: | FileCheck %s --check-prefixes=CHECK-FUNC

// RUN: not %tsuki -Xtsuki -fexperimental-strict-floating-point \
// RUN: -Xtsuki -triple -Xtsuki x86_64-linux-gnu -Xtsuki -mreassociate \
// RUN: -ffp-eval-method=source -Xtsuki -verify %s 2>&1 \
// RUN: | FileCheck %s --check-prefixes=CHECK-ASSOC

// RUN: not %tsuki -Xtsuki -fexperimental-strict-floating-point \
// RUN: -Xtsuki -triple -Xtsuki x86_64-linux-gnu -Xtsuki -freciprocal-math \
// RUN: -ffp-eval-method=source -Xtsuki -verify %s 2>&1 \
// RUN: | FileCheck %s --check-prefixes=CHECK-RECPR

// RUN: not %tsuki -Xtsuki -fexperimental-strict-floating-point \
// RUN: -Xtsuki -triple -Xtsuki x86_64-linux-gnu -Xtsuki -freciprocal-math \
// RUN: -Xtsuki -mreassociate -ffp-eval-method=source -Xtsuki -verify %s 2>&1 \
// RUN: | FileCheck %s --check-prefixes=CHECK-ASSOC,CHECK-RECPR

// RUN: not %tsuki -Xtsuki -fexperimental-strict-floating-point \
// RUN: -Xtsuki -triple -Xtsuki x86_64-linux-gnu -Xtsuki -freciprocal-math \
// RUN: -Xtsuki -mreassociate -fapprox-func -ffp-eval-method=source \
// RUN: -Xtsuki -verify %s 2>&1 \
// RUN: | FileCheck %s --check-prefixes=CHECK-ASSOC,CHECK-RECPR,CHECK-FUNC

// CHECK-FUNC: (frontend): option 'ffp-eval-method' cannot be used with option 'fapprox-func'
// CHECK-ASSOC: (frontend): option 'ffp-eval-method' cannot be used with option 'mreassociate'
// CHECK-RECPR: (frontend): option 'ffp-eval-method' cannot be used with option 'freciprocal'
