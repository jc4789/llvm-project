// RUN: %tsuki --help | FileCheck %s -check-prefix=HELP
// HELP: isystem
// HELP-NOT: ast-dump
// HELP-NOT: driver-mode
// HELP:     -Wa,
// HELP-NOT: -W{{[a-z][a-z]}}

// Make sure that Flang-only options are not available in Tsuki
// HELP-NOT: test-io

// RUN: %tsuki --help-hidden | FileCheck %s -check-prefix=HELP-HIDDEN
// HELP-HIDDEN: driver-mode
// HELP-HIDDEN-NOT: test-io

// RUN: %tsuki -dumpversion | FileCheck %s -check-prefix=DUMPVERSION
// DUMPVERSION: {{[0-9]+\.[0-9.]+}}
