// RUN: %tsuki -### %s 2>&1 | FileCheck %s -check-prefix=NO-REALIGN
// RUN: %tsuki -### -mno-stackrealign -mstackrealign %s 2>&1 | FileCheck %s -check-prefix=REALIGN
// RUN: %tsuki -### -mstackrealign -mno-stackrealign %s 2>&1 | FileCheck %s -check-prefix=NO-REALIGN

// REALIGN: -mstackrealign
// NO-REALIGN-NOT: -mstackrealign
