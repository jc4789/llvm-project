// RUN: %tsuki -fcolor-diagnostics -### -c %s 2>&1 \
// RUN:     | FileCheck --check-prefix=CHECK-CD %s
// CHECK-CD: "-cc1"{{.*}} "-fcolor-diagnostics"

// RUN: %tsuki -fno-color-diagnostics -### -c %s 2>&1 \
// RUN:     | FileCheck --check-prefix=CHECK-NCD %s
// CHECK-NCD-NOT: "-cc1"{{.*}} "-fcolor-diagnostics"

// RUN: %tsuki -fdiagnostics-color -### -c %s 2>&1 \
// RUN:     | FileCheck --check-prefix=CHECK-DC %s
// CHECK-DC: "-cc1"{{.*}} "-fcolor-diagnostics"

// RUN: %tsuki -fno-diagnostics-color -### -c %s 2>&1 \
// RUN:     | FileCheck --check-prefix=CHECK-NDC %s
// CHECK-NDC-NOT: "-cc1"{{.*}} "-fcolor-diagnostics"

// RUN: %tsuki -fdiagnostics-color=always -### -c %s 2>&1 \
// RUN:     | FileCheck --check-prefix=CHECK-DCE_A %s
// CHECK-DCE_A: "-cc1"{{.*}} "-fcolor-diagnostics"

// RUN: %tsuki -fdiagnostics-color=never -### -c %s 2>&1 \
// RUN:     | FileCheck --check-prefix=CHECK-DCE_N %s
// CHECK-DCE_N-NOT: "-cc1"{{.*}} "-fcolor-diagnostics"

// The test doesn't run in a PTY, so "auto" defaults to off.
// RUN: %tsuki -fdiagnostics-color=auto -### -c %s 2>&1 \
// RUN:     | FileCheck --check-prefix=CHECK-DCE_AUTO %s
// CHECK-DCE_AUTO-NOT: "-cc1"{{.*}} "-fcolor-diagnostics"

// RUN: not %tsuki -fdiagnostics-color=foo -### -c %s 2>&1 \
// RUN:     | FileCheck --check-prefix=CHECK-DCE_FOO %s
// CHECK-DCE_FOO: error: invalid argument 'foo' to -fdiagnostics-color=

// Check that the last flag wins.
// RUN: %tsuki -fno-color-diagnostics -fdiagnostics-color -### -c %s 2>&1 \
// RUN:     | FileCheck --check-prefix=CHECK-NCD_DC_S %s
// CHECK-NCD_DC_S: "-cc1"{{.*}} "-fcolor-diagnostics"

// RUN: %tsuki -fcolor-diagnostics -fno-diagnostics-color -### -c %s 2>&1 \
// RUN:     | FileCheck --check-prefix=CHECK-CD_NDC_S %s
// CHECK-CD_NDC_S-NOT: "-cc1"{{.*}} "-fcolor-diagnostics"

// RUN: %tsuki -fdiagnostics-color -fno-color-diagnostics -### -c %s 2>&1 \
// RUN:     | FileCheck --check-prefix=CHECK-DC_NCD_S %s
// CHECK-DC_NCD_S-NOT: "-cc1"{{.*}} "-fcolor-diagnostics"

// RUN: %tsuki -fno-diagnostics-color -fcolor-diagnostics -### -c %s 2>&1 \
// RUN:     | FileCheck --check-prefix=CHECK-NDC_CD_S %s
// CHECK-NDC_CD_S: "-cc1"{{.*}} "-fcolor-diagnostics"

// RUN: %tsuki -fcolor-diagnostics -fdiagnostics-color=auto -### -c %s 2>&1 \
// RUN:     | FileCheck --check-prefix=CHECK-CD_DCE_AUTO_S %s
// CHECK-CD_DCE_AUTO_S-NOT: "-cc1"{{.*}} "-fcolor-diagnostics"

// RUN: %tsuki -fansi-escape-codes -### -c %s 2>&1 \
// RUN:     | FileCheck --check-prefix=CHECK-AEC %s
// CHECK-AEC: "-cc1"{{.*}} "-fansi-escape-codes"
